#include "piston.hpp"

#include <stdexcept>

#include "duct.hpp"

namespace aero {
namespace {

constexpr double kCv = kGasR / (kGamma - 1.0);
constexpr double kCp = kCv + kGasR;
constexpr double kChokedFlow = 0.673;   // mass-flow function at the critical ratio
constexpr double kChargeHeat = 2.70e6;  // J released per kg of fresh charge
constexpr double kManifoldTemp = 320.0;  // unboosted
constexpr double kBoostHeating = 60.0;   // K per bar the blower adds
constexpr double kWallTemp = 460.0;
constexpr double kAmbient = 288.15;
constexpr double kDeg = kPi / 180.0;
constexpr double kPrime = 1.4;  // richness after a few strokes of the primer

// Mass flow (kg/s) through a valve of effective area `area` from gas at `up`,
// `temperature` into a space at `down`. `stiffness` is how fast the pressure
// difference collapses per unit of mass flow, within this time step: the filling
// or emptying of the cylinder plus the wave the flow launches into the pipe.
// Solving for both at once keeps the junction stable when the valve is wide
// open and the pressures are nearly equal, where an explicit step would chatter.
double valveFlow(double up, double down, double temperature, double area, double stiffness) {
  const double rt = kGasR * temperature;
  const double choked = kChokedFlow * area * up / std::sqrt(rt);
  const double k2 = 2.0 * square(area) * up / rt;  // m^2 = k2 * (pressure difference)
  const double b = 0.5 * k2 * stiffness;
  const double subsonic = std::sqrt(b * b + k2 * (up - down)) - b;
  return std::min(choked, subsonic);
}

// Open flow area 0..1 across a valve event: the cam eases the valve off its
// seat, then the port rather than the lift becomes the bottleneck.
double valveOpening(double angle, double opens, double closes) {
  if (angle <= opens || angle >= closes) return 0.0;
  const double s = std::sin(kPi * (angle - opens) / (closes - opens));
  const double lift = s * std::sqrt(s);
  return lift * (2.0 - lift);
}

struct Cylinder {
  double firing = 0;                // degrees
  double cosFiring = 1, sinFiring = 0;
  double mass = 1e-3, temperature = 400, volume = 1e-3, pressure = kAtmosphere;
  double fresh = 0;                 // kg of unburnt charge aboard
  double lastAngle = 0;
  double burnAngle = -1;            // degrees since ignition, < 0 when not burning
  double burnSpan = 60;
  double burnHeat = 0, burntFraction = 0;
  double strength = 1.0;            // this cylinder's constant deviation
  double lash = 0.0;                // crank degrees its exhaust valve opens late and shuts early
  double richness = 1.0;            // how rich the manifold happens to feed it
  bool burnt = false;               // the last charge did
  bool unburnt = false;             // the last charge never lit
  int outlet = 0;
};

struct Outlet {
  int side = 0;
  double endArea = 1e-3, endDiameter = 0.036;
  std::vector<int> cylinders;
  std::vector<Duct> tail;
  OnePole endReflection, shadow{900.0};
  DelayLine air{64.0};  // to the listener, relative to the middle of the engine
  double airDelay = 32.0;
  Vec3 position;
  BandNoise hiss;
  double lastFlow = 0;
  double velocity = 0;
  BandNoise flame;                  // the tail of the burn, out in the open
  double flare = 1, flareShown = 1; // how much of it this puff brought along
  double breath = 0;                // m^3/s, outflow smoothed over the length of a collector
  double burntGas = 0;              // the share of it that is fresh from a cylinder that fired
  double pop = 0, popShown = 0;
  Svf popTone;
};

class PistonEngine final : public Engine {
 public:
  PistonEngine(const PistonSpec& spec, std::uint64_t seed)
      : spec_(spec), rng_(seed), propeller_(spec.propeller, seed * 31 + 7) {
    if (spec_.schedule.size() < 2 || spec_.cylinders.empty() || spec_.outlets.empty())
      throw std::invalid_argument("incomplete piston engine description");
    buildCylinders();
    buildExhaust();
    buildStructure();
    const double omegaMax = spec_.schedule.back().rpm * kTwoPi / 60.0;
    ratedOmega_ = omegaMax;
    propCoeff_ = spec_.ratedPower / (omegaMax * omegaMax * omegaMax);
    sweptTotal_ = sweptVolume_ * static_cast<double>(cylinders_.size());
    lever_ = spec_.schedule.front().lever;
  }

  void start() override {
    if (phase_ == Phase::Running || automatic_) return;
    if (phase_ != Phase::Starting) fuel_ = false;
    if (spec_.fuelMoment != FuelMoment::BeforeCranking) crank();
    automatic_ = true;
  }

  void stop() override {
    automatic_ = starter_ = fuel_ = false;
    fault_ = Advice::None;
    if (phase_ == Phase::Off || phase_ == Phase::Stopping) return;
    phase_ = Phase::Stopping;
    starterEngaged_ = false;
  }

  void setStarter(bool on) override {
    automatic_ = false;
    if (on && !starter_ && phase_ != Phase::Running) crank();
    if (!on) starter_ = false;
  }

  void setFuel(bool on) override {
    automatic_ = false;
    fuel_ = on;
    if (!on && phase_ == Phase::Running) phase_ = Phase::Stopping;
    // Back on while it still spins: the propeller has kept it going.
    if (on && phase_ == Phase::Stopping && omegaSmooth_ * 60.0 / kTwoPi > 0.7 * leverRpm(0.0)) phase_ = Phase::Running;
  }

  void settle(double throttle, double airspeed) override {
    setThrottle(throttle);
    phase_ = Phase::Running;
    mixture_ = richness_ = 1.0;
    fuel_ = true;
    automatic_ = starter_ = starterEngaged_ = false;
    lever_ = throttle_;
    omega_ = leverRpm(lever_) * kTwoPi / 60.0;
    omegaSmooth_ = omega_;
    load_ = leverAt(lever_).load;
    manifold_ = std::min(spec_.maxManifold * 1e5, pressureFor(leverRpm(lever_), load_));
    std::array<StemFrame, kBlock> scratch;
    Aspect aspect;
    aspect.airspeed = airspeed;
    // Let the plumbing fill, the gas warm up and the rpm loop find its trim.
    for (int i = 0; i < static_cast<int>(7.0 * kSampleRate / kBlock); ++i) process(scratch, aspect);
  }

  void setSpecial(bool on) override { ignitionCut_ = on && spec_.rotary; }

  void process(std::span<StemFrame> out, const Aspect& aspect) override {
    if (phase_ == Phase::Off) {
      std::fill(out.begin(), out.end(), StemFrame{});
      // Nothing sounds, but the dials find their way back to rest, and an open
      // fuel valve wets the intake.
      const double dt = static_cast<double>(out.size()) * kDt;
      if (automatic_) fuel_ = true;
      feed(dt, 0.0);
      if (automatic_ && richness_ >= 1.2) crank();
      manifold_ += (kAtmosphere - manifold_) * smoothingCoeff(0.6, dt);
      probeTemp_ += (kAmbient - probeTemp_) * smoothingCoeff(12.0, dt);
      return;
    }
    control(static_cast<double>(out.size()) * kDt, aspect);
    for (std::size_t n = 0; n < out.size(); ++n) {
      out[n] = tick();
      propAngles_[n] = propAngle_, gearAngles_[n] = gearPhase_, impellerAngles_[n] = superchargerPhase_, whine_[n] = whineLevel_ * (1.0 + 12.0 * whineDrift_);
    }
    const Block propeller = propeller_.render(propAngles_);
    for (std::size_t n = 0; n < out.size(); ++n) out[n][Stem::Propeller] = propeller[n];
    if (spec_.superchargerRatio > 0.0) addWhine(out);
    if (spec_.reductionTeeth > 0) addGears(out);
  }

  Telemetry telemetry() const override {
    Telemetry t;
    t.phase = phase_;
    t.starter = starter_;
    t.fuel = fuel_;
    t.automatic = automatic_;
    t.advice = advice();
    const double rpm = std::abs(omegaSmooth_) * 60.0 / kTwoPi;  // it may kick back as it stops
    t.add({"RPM", "", rpm, rpm / spec_.schedule.back().rpm, phase_ == Phase::Running ? 0.0 : spec_.sparkRpm / spec_.schedule.back().rpm});
    // A rotary draws its air through the valves in the heads: nothing there to put a gauge on.
    if (!spec_.rotary) t.add({"MAP", "inHg", manifold_ / 3386.4, manifold_ / (spec_.maxManifold * 1e5)});
    if (spec_.propRatio != 1.0) t.add({"PROP", "rpm", rpm * spec_.propRatio, rpm / spec_.schedule.back().rpm});
    t.add({"EGT", "C", probeTemp_ - 273.15, (probeTemp_ - 273.15) / 1000.0});
    return t;
  }

 private:
  // ---------------------------------------------------------- construction

  void buildCylinders() {
    pistonArea_ = kPi / 4.0 * square(spec_.bore);
    crankRadius_ = 0.5 * spec_.stroke;
    rod_ = crankRadius_ * spec_.rodRatio;
    sweptVolume_ = pistonArea_ * spec_.stroke;
    clearance_ = sweptVolume_ / (spec_.compression - 1.0);
    exhaustArea_ = 0.62 * kPi / 4.0 * square(0.42 * spec_.bore);
    intakeArea_ = 0.62 * kPi / 4.0 * square(0.50 * spec_.bore);

    for (const CylinderSpec& c : spec_.cylinders) {
      Cylinder cyl;
      cyl.firing = c.firingAngle;
      cyl.cosFiring = std::cos(c.firingAngle * kDeg);
      cyl.sinFiring = std::sin(c.firingAngle * kDeg);
      cyl.outlet = c.outlet;
      // No two cylinders are quite alike: some 8 % in charge, and two degrees of
      // crank in valve timing (tappet gap, worn cam). That fills in the half orders.
      cyl.strength = 1.0 + 0.08 * std::clamp(rng_.gauss(), -2.0, 2.0);
      cyl.lash = 2.0 * std::clamp(rng_.gauss(), -2.0, 2.0);
      cyl.richness = std::exp(0.35 * rng_.gauss() - 0.06);  // carburettors never share fairly
      cyl.volume = volumeAt(std::sin(-c.firingAngle * kDeg), std::cos(-c.firingAngle * kDeg));
      cyl.temperature = kWallTemp;
      cyl.mass = kAtmosphere * cyl.volume / (kGasR * cyl.temperature);
      cyl.lastAngle = wrap720(-c.firingAngle);
      cylinders_.push_back(cyl);
      runners_.emplace_back(c.runner, spec_.runnerDiameter);
    }
  }

  void buildExhaust() {
    for (const ExhaustOutlet& o : spec_.outlets) {
      Outlet outlet;
      outlet.side = o.side;
      outlet.position = o.position;
      double diameter = spec_.runnerDiameter;
      for (const PipeSection& s : o.tail) {
        outlet.tail.emplace_back(s.length, s.diameter);
        diameter = s.diameter;
      }
      outlet.endArea = kPi / 4.0 * square(diameter);
      outlet.endDiameter = std::sqrt(outlet.endArea * 4.0 / kPi);
      outlet.flame.set(500.0, 0.4);
      outlet.popTone.set(900.0, 0.7);  // so that outside it falls by 6 dB an octave, as the roar of flames does
      outlet.endReflection.setCutoff(0.8 * 580.0 / (kPi * diameter));
      outlets_.push_back(std::move(outlet));
    }
    for (std::size_t i = 0; i < cylinders_.size(); ++i)
      outlets_.at(static_cast<std::size_t>(cylinders_[i].outlet)).cylinders.push_back(static_cast<int>(i));
    for (const Outlet& o : outlets_)
      if (o.cylinders.empty() || (o.cylinders.size() > 1 && o.tail.empty()))
        throw std::invalid_argument("exhaust outlet needs one cylinder, or a tail pipe to merge several");
    setExhaustGas(700.0);
  }

  void buildStructure() {
    // A few broad crankcase and cowling modes, scaled by engine size.
    const double size = std::cbrt(sweptVolume_ * static_cast<double>(spec_.cylinders.size()) / 6e-3);
    const std::array<double, 5> base = {310, 740, 1350, 2500, 4300};
    for (std::size_t i = 0; i < modes_.size(); ++i) {
      const double detune = rng_.range(0.93, 1.07);
      const double q = rng_.range(3.5, 5.5);  // drawn one by one: argument order is up to the compiler
      modes_[i].bandpass(base[i] / std::pow(size, 0.6) * detune, q);
    }
    intakeTone_.set(180.0 / size, 0.9);
  }

  // --------------------------------------------------------------- control

  struct Lever {
    double rpm, load;
  };
  Lever leverAt(double u) const {
    const auto& s = spec_.schedule;
    std::size_t i = 1;
    while (i + 1 < s.size() && u > s[i].lever) ++i;
    const double t = clamp01((u - s[i - 1].lever) / (s[i].lever - s[i - 1].lever));
    return {lerp(s[i - 1].rpm, s[i].rpm, t), lerp(s[i - 1].load, s[i].load, t)};
  }
  double leverRpm(double u) const { return leverAt(u).rpm; }

  // Manifold pressure that should hold this speed and load, Pa.
  double pressureFor(double rpm, double load) const {
    const double omega = rpm * kTwoPi / 60.0;
    const double wanted = propCoeff_ * load * square(omega) + frictionTorque(omega);
    return 0.12e5 + wanted * 2.0 * kTwoPi / sweptTotal_ / 10.5;  // from the four-stroke IMEP
  }

  void control(double dt, const Aspect& aspect) {
    lever_ += std::clamp(throttle_ - lever_, -dt / 0.5, dt / 0.9);
    Lever target = leverAt(lever_);
    // A fixed-pitch propeller is stalled and heavy until the aircraft moves, so
    // a brakes-on run never reaches the rated speed.
    const double bite = lerp(spec_.staticLoad, 1.0, clamp01(aspect.airspeed / 50.0));
    target.load *= bite;
    if (lever_ > 0.0) target.rpm = std::max(spec_.schedule.front().rpm, target.rpm / std::sqrt(bite));
    const double rpm = omegaSmooth_ * 60.0 / kTwoPi;
    const double idleRpm = spec_.schedule.front().rpm;
    load_ += (target.load - load_) * smoothingCoeff(0.25, dt);

    switch (phase_) {
      case Phase::Starting: runStarter(dt, rpm, idleRpm); break;
      case Phase::Stopping:
        mixture_ = std::max(0.0, mixture_ - dt / 0.6);
        break;
      default: mixture_ = 1.0;
    }
    if (phase_ != Phase::Starting) feed(dt, rpm / idleRpm);
    cartridge_ = cartridge_ < 1e-3 ? 0.0 : cartridge_ * std::exp(-dt / 0.55);
    // Held on the blip switch for too long, a rotary simply stops.
    stalled_ = phase_ == Phase::Running && rpm < 0.08 * idleRpm ? stalled_ + dt : 0.0;
    if (stalled_ > 0.3) stop();

    // Throttle plate: feed-forward from the torque needed, trimmed by the rpm
    // error, exactly the job a pilot's hand and the propeller governor do.
    const double error = std::clamp((target.rpm - rpm) / spec_.schedule.back().rpm, -0.25, 0.25);
    // The idle stop leaves a crack that passes a little less air than idling needs; the
    // faster the engine turns against it, the deeper the vacuum.
    const double crack = 0.80 * pressureFor(idleRpm, spec_.schedule.front().load);
    const double closed = std::max(0.20e5, crack * std::min(1.0, idleRpm / std::max(rpm, 1.0)));
    // A blower makes no boost until it is spinning.
    const double boost = std::max(0.0, spec_.maxManifold * 1e5 - kAtmosphere);
    const double open = std::min(spec_.maxManifold * 1e5, kAtmosphere + 1.5 * boost * square(rpm / spec_.schedule.back().rpm));
    const double feedForward = std::clamp(pressureFor(target.rpm, target.load), closed, open);
    // At idle, act on the error and trim slowly: a heavy propeller answers late,
    // and an eager trim makes it hunt.
    const double brisk = smoothstep(0.2, 0.6, rpm / spec_.schedule.back().rpm);
    // Idle and power need different trims. One shared by both would starve the
    // engine for ten seconds after every chop, until it had unlearnt the other.
    const double opened = smoothstep(0.0, 0.3, lever_);
    const double wish = feedForward + lerp(idleTrim_, powerTrim_, opened) + lerp(2.5e5, 1.1e5, brisk) * error;
    // Learn only from an engine that has arrived where the lever wants it, and
    // not with the plate against either stop, where there is nothing to trim.
    const bool pinned = (wish < closed && error < 0.0) || (wish > open && error > 0.0);
    const bool arrived = std::abs(throttle_ - lever_) < 0.01 && (std::abs(error) < 0.12 || rpm < idleRpm);
    if (phase_ == Phase::Running && arrived && !pinned) {
      const double step = error * dt * lerp(0.6e5, 1.4e5, brisk);
      idleTrim_ = std::clamp(idleTrim_ + (1.0 - opened) * step, -0.5e5, 0.8e5);
      powerTrim_ = std::clamp(powerTrim_ + opened * step, -0.5e5, 0.8e5);
    }
    double demand = std::clamp(wish, closed, open);
    // Nobody starts a piston engine on a closed throttle: crack it open, and
    // ease it back once the engine has caught and flared.
    if (phase_ == Phase::Starting) demand = std::max(demand, spec_.starter == StarterKind::HandSwing ? 0.90e5 : 0.62e5);
    // The manifold can only be pumped down as fast as the engine turns.
    const double pumping = 0.05 + 25.0 / std::max(20.0, rpm);
    manifold_ += (demand - manifold_) * smoothingCoeff(pumping, dt);
    portPressure_ = manifold_ * (1.0 + spec_.intakeTuning * square(speedFraction_));
    if (rpm < 0.3 * idleRpm) manifold_ += (kAtmosphere - manifold_) * smoothingCoeff(0.6, dt);
    chargeTemp_ = kManifoldTemp + kBoostHeating * std::max(0.0, manifold_ / 1e5 - 1.0);

    // The probe sees burnt gas only while something burns. It reads less than the gas that
    // leaves the cylinder: it sits between the pulses, and in a mixture that is rich for power.
    const bool burning = mixture_ > 0.0;
    probeTemp_ += ((burning ? exhaustTemp_ * lerp(0.96, spec_.probeAtPower, loadFraction_) : kAmbient) - probeTemp_) * smoothingCoeff(burning ? 1.0 : 12.0, dt);
    setExhaustGas(exhaustTemp_);
    for (Outlet& o : outlets_) {
      const double speed = std::abs(o.velocity);
      o.hiss.set(std::clamp(0.22 * std::max(speed, 60.0) / o.endDiameter, 300.0, 7000.0), 0.6);
      const double facing = o.side == 0 ? 0.0 : o.side * aspect.toListener.y;
      outletDirect_.at(static_cast<std::size_t>(&o - outlets_.data())) = 0.72 + 0.28 * facing;
      const double lead = o.position.x * aspect.toListener.x + o.position.y * aspect.toListener.y + o.position.z * aspect.toListener.z;
      const double wantedDelay = std::clamp(32.0 - lead / kSoundSpeed * kSampleRate, 2.0, 62.0);
      o.airDelay = primed_ ? o.airDelay + std::clamp(wantedDelay - o.airDelay, -0.5, 0.5) : wantedDelay;
    }
    primed_ = true;
    aspect_ = aspect;

    const double propOmega = omegaSmooth_ * spec_.propRatio;
    const double torque = propCoeff_ * load_ * square(omegaSmooth_);
    const double power = torque * std::abs(omegaSmooth_);
    PropellerState state;
    state.omega = propOmega;
    state.airspeed = aspect.airspeed;
    state.torque = torque / spec_.propRatio;
    const double disc = kPi / 4.0 * square(spec_.propeller.diameter);
    const double staticThrust = std::cbrt(2.0 * kAirDensity * disc) * std::pow(0.62 * power, 2.0 / 3.0);
    state.thrust = std::min(staticThrust, 0.82 * power / std::max(1.0, aspect.airspeed));
    state.cosAxis = aspect.toListener.x;
    propeller_.update(state);

    // Throttle shut at speed: the cylinders hold more burnt gas than fresh, and
    // many charges fail to light.
    overrun_ = smoothstep(1.3, 1.8, rpm / idleRpm) * smoothstep(0.32e5, 0.24e5, manifold_);
    loadFraction_ = clamp01((manifold_ - 0.25e5) / (spec_.maxManifold * 1e5 - 0.25e5));
    speedFraction_ = std::abs(omegaSmooth_) / ratedOmega_;
    whineLevel_ = spec_.superchargerLevel * std::pow(speedFraction_, 4.0) * (0.35 + 0.65 * loadFraction_);
  }

  // ------------------------------------------------------------- starting

  void crank() {
    if (phase_ != Phase::Starting) powerTrim_ = 0.0;  // how much air it idles on, it remembers
    // Every new attempt gets its strokes of the primer first.
    if (spec_.fuelMoment != FuelMoment::BeforeCranking) richness_ = std::max(richness_, kPrime);
    phase_ = Phase::Starting;
    fault_ = Advice::None;
    starter_ = starterEngaged_ = true;
    cranked_ = awake_ = 0.0;
    // Pistons that move already carry the crank past its dead centres.
    turned_ = omegaSmooth_ * 60.0 / kTwoPi > 0.4 * spec_.crankingRpm ? 10.0 : 0.0;
    firings_ = 0;
    if (spec_.starter == StarterKind::Cartridge) cartridge_ = 1.0;
  }

  // Fuel in the intake against what the air passing through could burn; 1 is a
  // proper mixture. The boost pump pushes fuel in however slowly the engine
  // turns, so an early mixture lever drowns it, unless cylinders are already
  // firing and use up the excess. A primed engine with the
  // lever still shut fires, picks up speed and has burnt its prime a second later.
  void feed(double dt, double breathing) {
    double inflow = breathing;
    if (spec_.fuelMoment == FuelMoment::WhenFiring) {
      const double excess = std::clamp(spec_.standingFlow + 1.2 * breathing, 0.0, std::max(0.0, 0.8 - breathing));
      inflow = fuel_ ? breathing + excess * (1.0 - alive_) : 0.0;
    }
    alive_ *= std::exp(-dt / 0.6);
    if (spec_.fuelMoment == FuelMoment::BeforeCranking) {
      // Into a standing engine the pump sprays freely; past a proper mixture most of it drains away.
      const double standing = richness_ < 1.3 ? 0.33 : 0.12;
      inflow = !fuel_ ? 0.0 : phase_ == Phase::Off ? standing : 1.05 * breathing;
    }
    // A cartridge pushes once. Such an engine is primed well, and the film on its cold
    // walls lasts a little longer, or a slow hand on the mixture lever is always late.
    const bool film = spec_.starter == StarterKind::Cartridge && phase_ == Phase::Starting && !fuel_;
    richness_ += (inflow - richness_ * (breathing + 0.01)) * std::min(1.0, dt / (film ? 0.8 : 0.5));
    richness_ = std::clamp(richness_, 0.0, 6.0);
  }
  double burnable() const { return smoothstep(0.30, 0.65, richness_) * smoothstep(2.4, 1.8, richness_); }

  // Do the plugs spark? Two kinds of engine leave that to the pilot's timing.
  bool sparking() const {
    const bool pilots = spec_.fuelMoment == FuelMoment::AfterBlades || spec_.fuelMoment == FuelMoment::Anytime;
    if (pilots) return fuel_ && std::abs(omegaSmooth_) * 60.0 / kTwoPi >= spec_.sparkRpm;
    return cranked_ > spec_.catchSeconds;
  }
  double bladesSeen() const { return turned_ * spec_.propRatio * spec_.propeller.blades; }

  void runStarter(double dt, double rpm, double idleRpm) {
    cranked_ += dt;
    turned_ += std::abs(omegaSmooth_) * dt / kTwoPi;
    if (automatic_) crew();
    feed(dt, rpm / idleRpm);
    // Cold cylinders join in one after another.
    awake_ = sparking() ? std::min(1.0, std::max(awake_, 0.12) + dt / spec_.wakeSeconds) : 0.0;
    // Sparks timed for running speed catch a crawling piston on its way up.
    const bool tooSlow = spec_.fuelMoment == FuelMoment::AfterBlades && bladesSeen() < 2.5;
    mixture_ = burnable() * (sparking() && tooSlow ? 1.0 : awake_);

    const bool spent = spec_.starter == StarterKind::Cartridge && cartridge_ < 0.02;
    if (rpm > std::max(1.6 * spec_.crankingRpm, 0.55 * idleRpm)) {
      starterEngaged_ = false;
      if (firings_ > 0 && !automatic_) starter_ = false;  // the key springs back
    } else if (rpm < 0.7 * spec_.crankingRpm) {
      starterEngaged_ = starter_;  // it was only coasting
    }
    if (spent || !starter_) starterEngaged_ = false;
    if (spent && rpm < 0.7 * spec_.crankingRpm) starter_ = false;
    if (fuel_ && !starterEngaged_ && rpm > 0.7 * idleRpm && mixture_ > 0.7) {
      phase_ = Phase::Running;
      automatic_ = starter_ = false;
    } else if (!starter_ && rpm < 0.4 * spec_.crankingRpm) {
      phase_ = Phase::Stopping;
      if (fault_ == Advice::None && firings_ > 0 && !fuel_) fault_ = Advice::Starved;
      if (automatic_) crank();  // and once more
    }
  }

  void crew() {
    switch (spec_.fuelMoment) {
      case FuelMoment::WhenFiring:
        // Someone else may have flooded it: then the lever goes shut until it clears.
        fuel_ = richness_ < 2.1 && (fuel_ || (firings_ > 1 && richness_ < 1.5));
        if (!fuel_ && richness_ < 0.7) richness_ = kPrime;  // slow to catch: prime again
        break;
      case FuelMoment::AfterBlades: fuel_ = bladesSeen() >= 4.0; break;
      default: fuel_ = true;
    }
  }

  Advice advice() const {
    if (phase_ == Phase::Running) return Advice::Idle;
    if (ignitionCut_) return Advice::NoSparks;
    const bool drowned = richness_ > 2.1;
    const bool still = phase_ == Phase::Off;
    if (still && drowned) return Advice::Flooded;
    // Two kinds of engine want this control moved before anything turns.
    const bool first = spec_.fuelMoment == FuelMoment::BeforeCranking || spec_.fuelMoment == FuelMoment::Anytime;
    if (still && first) {
      if (!fuel_) return Advice::FuelNow;
      return spec_.fuelMoment == FuelMoment::BeforeCranking && richness_ < 1.0 ? Advice::Wait : Advice::StarterNow;
    }
    if ((still || phase_ == Phase::Stopping) && fault_ != Advice::None) return fault_;
    if (still) return fuel_ ? Advice::NoStarter : Advice::Rest;
    if (phase_ == Phase::Stopping) return Advice::None;
    if (drowned) return Advice::Flooded;
    if (!fuel_) {
      if (first) return Advice::FuelNow;
      // While the starter turns it, fuel still saves the day.
      const bool late = starter_ && firings_ > 0 && spec_.fuelMoment == FuelMoment::WhenFiring;
      if (richness_ < 0.4 && !late) return Advice::Starved;
      if (spec_.fuelMoment == FuelMoment::AfterBlades) return bladesSeen() < 4.0 ? Advice::Wait : Advice::FuelNow;
      return firings_ > 0 ? Advice::FuelNow : Advice::Wait;
    }
    return firings_ > 0 ? Advice::Climbing : Advice::Lighting;
  }

  void setExhaustGas(double temperature) {
    exhaustSound_ = std::sqrt(kGamma * kGasR * temperature);
    exhaustDensity_ = kAtmosphere / (kGasR * temperature);
    for (Duct& d : runners_) d.setGas(exhaustSound_, exhaustDensity_);
    for (Outlet& o : outlets_)
      for (Duct& d : o.tail) d.setGas(exhaustSound_, exhaustDensity_);
  }

  double frictionTorque(double omega) const {
    const double speed = square(omega / ratedOmega_);
    const double fmep = 0.75e5 + 0.75e5 * speed;
    return fmep * sweptTotal_ / (2.0 * kTwoPi) + spec_.superchargerDrive * spec_.ratedPower / ratedOmega_ * speed;
  }

  // ------------------------------------------------------------ audio rate

  static double wrap720(double a) {
    a = std::fmod(a, 720.0);
    return a < 0.0 ? a + 720.0 : a;
  }

  double volumeAt(double s, double c) const {
    const double root = std::sqrt(rod_ * rod_ - square(crankRadius_ * s));
    return clearance_ + pistonArea_ * (crankRadius_ * (1.0 - c) + rod_ - root);
  }

  StemFrame tick() {
    const double sinCrank = std::sin(crank_ * kDeg);
    const double cosCrank = std::cos(crank_ * kDeg);
    double gasTorque = 0.0;
    double intakeFlow = 0.0;
    double knock = 0.0;

    for (Duct& d : runners_) d.listen();
    for (std::size_t i = 0; i < cylinders_.size(); ++i)
      stepCylinder(cylinders_[i], runners_[i], sinCrank, cosCrank, gasTorque, intakeFlow, knock);

    turnCrank(gasTorque);

    StemFrame out;
    out[Stem::Exhaust] = exhaust();
    out[Stem::Inlet] = intake(intakeFlow);
    out[Stem::Mechanical] = mechanical(knock);
    return out;
  }

  void stepCylinder(Cylinder& c, Duct& runner, double sinCrank, double cosCrank, double& gasTorque, double& intakeFlow, double& knock) {
    const double s = sinCrank * c.cosFiring - cosCrank * c.sinFiring;
    const double k = cosCrank * c.cosFiring + sinCrank * c.sinFiring;
    const double root = std::sqrt(rod_ * rod_ - square(crankRadius_ * s));
    const double volume = clearance_ + pistonArea_ * (crankRadius_ * (1.0 - k) + rod_ - root);
    const double leverArm = pistonArea_ * crankRadius_ * s * (1.0 + crankRadius_ * k / root);  // dV/dtheta

    double angle = crank_ - c.firing;
    if (angle < 0.0) angle += 720.0;

    double energy = -c.pressure * (volume - c.volume);  // compression work
    c.volume = volume;

    // Ignition, 25 degrees before top dead centre.
    if (angle >= 695.0 && c.lastAngle < 695.0 && c.lastAngle > 600.0) ignite(c);
    if (c.burnAngle >= 0.0) {
      c.burnAngle += std::max(0.0, omega_) * kDt / kDeg;
      const double y = c.burnAngle / c.burnSpan;
      const double burnt = y >= 1.15 ? 1.0 : 1.0 - std::exp(-5.0 * y * y * y);
      energy += c.burnHeat * (burnt - c.burntFraction);
      c.burntFraction = burnt;
      if (y >= 1.15) c.burnAngle = -1.0;
    }

    const double wallArea = 2.0 * pistonArea_ + 4.0 * volume / spec_.bore;
    energy -= (90.0 + 4.5e-4 * c.pressure) * wallArea * (c.temperature - kWallTemp) * kDt;

    // Exhaust valve. The port sees the wave already travelling in the runner.
    const double impedance = runner.impedance();
    const auto cylinderStiffness = [&] { return kGamma * kGasR * c.temperature * kDt / volume; };
    double exhaustFlow = 0.0;  // kg/s, positive out of the cylinder
    const double exhaustOpening = valveOpening(angle, spec_.exhaustOpens + c.lash, spec_.exhaustCloses - c.lash);
    if (exhaustOpening > 0.0 && c.lastAngle <= spec_.exhaustOpens + c.lash) release(c);
    if (exhaustOpening > 0.0) {
      const double port = std::max(0.2 * kAtmosphere, kAtmosphere + 2.0 * runner.atNear);
      const double area = exhaustArea_ * exhaustOpening;
      if (c.pressure > port) {
        exhaustFlow = valveFlow(c.pressure, port, c.temperature, area, cylinderStiffness() + impedance);
        const double dm = exhaustFlow * kDt;
        energy -= dm * (kCp - kCv) * c.temperature;
        c.fresh *= 1.0 - dm / c.mass;
        c.mass -= dm;
        exhaustTemp_ += (std::clamp(c.temperature, 450.0, 1400.0) - exhaustTemp_) * std::min(1.0, 2.0 * dm / sweptTotal_);
      } else {
        exhaustFlow = -valveFlow(port, c.pressure, exhaustTemp_, area, cylinderStiffness() + impedance);
        const double dm = -exhaustFlow * kDt;
        energy += dm * (kCp * exhaustTemp_ - kCv * c.temperature);
        c.mass += dm;
      }
    }
    runner.sendForward(runner.atNear + impedance * exhaustFlow);

    const double intakeOpening = valveOpening(angle, spec_.intakeOpens, spec_.intakeCloses);
    if (intakeOpening > 0.0) {
      const double area = intakeArea_ * intakeOpening;
      if (portPressure_ > c.pressure) {
        const double flow = valveFlow(portPressure_, c.pressure, chargeTemp_, area, kGamma * kGasR * chargeTemp_ * kDt / volume);
        const double dm = flow * kDt;
        energy += dm * (kCp * chargeTemp_ - kCv * c.temperature);
        c.mass += dm;
        c.fresh += dm;
        intakeFlow += flow / kAirDensity;
      } else {
        const double flow = valveFlow(c.pressure, portPressure_, c.temperature, area, cylinderStiffness());
        const double dm = flow * kDt;
        energy -= dm * (kCp - kCv) * c.temperature;
        c.fresh *= 1.0 - dm / c.mass;
        c.mass -= dm;
        intakeFlow -= flow / kAirDensity;
      }
    }

    c.temperature = std::clamp(c.temperature + energy / (c.mass * kCv), 180.0, 3600.0);
    const double pressure = c.mass * kGasR * c.temperature / volume;
    knock += pressure - c.pressure;
    c.pressure = pressure;
    gasTorque += (pressure - kAtmosphere) * leverArm;

    // Valves landing on their seats.
    for (const double closes : {spec_.exhaustCloses, spec_.intakeCloses})
      if (c.lastAngle < closes && angle >= closes) tappet_ += rng_.range(0.6, 1.4) * speedFraction_;
    c.lastAngle = angle;
  }

  void ignite(Cylinder& c) {
    const double residual = clamp01(1.0 - c.fresh / c.mass);
    const double lightLoad = 1.0 - loadFraction_;
    // Even at full power no two burns are alike: some 7 % in speed and strength.
    const double scatter = lerp(0.07, spec_.roughness, square(lightLoad));
    // A sound engine misses a beat now and then near idle, one or two charges in a
    // hundred, and never at work. One in a hundred makes the work of a cylinder scatter by
    // 10 %, which is where an engine is called rough.
    const double nearIdle = smoothstep(2.0, 1.2, omegaSmooth_ * 60.0 / kTwoPi / spec_.schedule.front().rpm);
    const double misfire = 0.12 * scatter * square(lightLoad) * nearIdle + smoothstep(0.45, 0.8, residual) * 0.6 + 2.0 * spec_.roughness * overrun_;
    const bool lit = !ignitionCut_ && rng_.chance(mixture_) && !rng_.chance(misfire);
    if (lit && spec_.fuelMoment == FuelMoment::AfterBlades && phase_ == Phase::Starting && bladesSeen() < 2.5) {
      // The charge throws the piston back the way it came, and the starter out.
      Outlet& o = outlets_[static_cast<std::size_t>(c.outlet)];
      o.pop = 35.0 / o.endArea;
      omega_ = -0.8 * std::abs(omega_);
      starter_ = starterEngaged_ = false;
      fault_ = Advice::KickedBack;
      return;
    }
    c.burnt = lit;
    if (!lit) {
      c.unburnt = mixture_ > 0.05;
      return;
    }
    const double quality = std::clamp(1.0 + scatter * rng_.gauss(), 0.35, 1.25) * lerp(0.55, 1.0, mixture_);
    ++firings_;
    alive_ = std::min(1.0, alive_ + 0.4);
    c.burnHeat = c.fresh * kChargeHeat * c.strength * quality;
    c.burnSpan = std::clamp(58.0 * (1.0 + 0.8 * residual) * (1.0 + scatter * rng_.gauss()), 40.0, 130.0);
    c.burnAngle = 0.0;
    c.burntFraction = 0.0;
    c.fresh = 0.0;
  }

  // The exhaust valve cracks open.
  void release(Cylinder& c) {
    Outlet& o = outlets_[static_cast<std::size_t>(c.outlet)];
    const double spread = 0.5 * square(1.0 - loadFraction_);
    o.flare = (c.burnt ? c.richness : 0.0) * std::exp(spread * (rng_.gauss() - 0.5 * spread));
    // The charge as a volume, smoothed over the same time as `breath`.
    if (c.burnt) o.burntGas += 0.0005 * kSampleRate / 0.3 * c.burnHeat / kChargeHeat / exhaustDensity_;
    // Unburnt charge goes down the hot pipe and may light there instead.
    if (c.unburnt && exhaustTemp_ > 600.0 && rng_.chance(spec_.afterfire * (1.15 - loadFraction_)))
      o.pop = 35.0 / o.endArea * lerp(0.1, 1.0, overrun_) * std::exp(0.5 * rng_.gauss() - 0.125);  // Pa: the same bang fills a stub better than a drainpipe
    c.unburnt = false;
  }

  void turnCrank(double gasTorque) {
    double torque = gasTorque - propCoeff_ * load_ * omega_ * std::abs(omega_);
    const double friction = frictionTorque(omega_);
    if (starterEngaged_) {
      const double top = spec_.crankingRpm * kTwoPi / 60.0;
      torque += std::max(0.0, 1.0 - omega_ / (1.35 * top)) * 4.5 * (frictionTorque(0.0) + 0.6e5 * sweptVolume_);
    }
    torque -= friction * std::clamp(omega_ / 0.6, -1.0, 1.0);
    omega_ += torque / spec_.inertia * kDt;
    omegaSmooth_ += 0.0007 * (omega_ - omegaSmooth_);

    crank_ += omega_ * kDt / kDeg;
    if (crank_ >= 720.0) crank_ -= 720.0;
    if (crank_ < 0.0) crank_ += 720.0;
    propAngle_ += omega_ * spec_.propRatio * kDt;
    if (propAngle_ > kTwoPi) propAngle_ -= kTwoPi;

    if (phase_ == Phase::Stopping && std::abs(omega_) < 0.4 && std::abs(gasTorque) < 1.3 * friction) {
      omega_ = 0.0;
      restTime_ += kDt;
      if (restTime_ > 0.6) phase_ = Phase::Off, restTime_ = 0.0;
    }
  }

  double exhaust() {
    double total = 0.0;
    for (std::size_t i = 0; i < outlets_.size(); ++i) {
      Outlet& o = outlets_[i];
      double arriving = 0.0;
      if (o.tail.empty()) {
        arriving = runners_[static_cast<std::size_t>(o.cylinders.front())].atFar;
      } else {
        for (Duct& d : o.tail) d.listen();
        scatterCollector(o);
        for (std::size_t k = 0; k + 1 < o.tail.size(); ++k) scatterStep(o.tail[k], o.tail[k + 1]);
        arriving = o.tail.back().atFar;
      }
      o.burntGas = flushed(0.9995 * o.burntGas);
      o.pop = flushed(0.996 * o.pop);
      o.popShown = flushed(o.popShown + 0.03 * (o.pop - o.popShown));  // even an explosion takes a moment to build
      if (o.popShown > 5.0) arriving += o.popTone.lowpass(o.popShown * rng_.range(-0.6, 1.4));

      // Open end: low frequencies turn back inverted, high ones escape. The jet
      // that each pulse drives out sheds vortices and soaks up the reflection,
      // so a stub barks once instead of ringing like a flute.
      const double mach = std::min(1.0, std::abs(o.lastFlow) / (o.endArea * exhaustSound_));
      const double reflected = -(1.0 - mach) / (1.0 + mach) * 0.96 * o.endReflection.low(arriving);
      if (o.tail.empty()) runners_[static_cast<std::size_t>(o.cylinders.front())].sendBackward(reflected);
      else o.tail.back().sendBackward(reflected);

      const double flow = (arriving - reflected) * o.endArea / (exhaustDensity_ * exhaustSound_);
      const double pulse = kAirDensity / (4.0 * kPi) * (flow - o.lastFlow) * kSampleRate;  // monopole
      o.lastFlow = flow;

      // Turbulence made by the jet that each pulse blows out of the pipe.
      // The pipe chokes at Mach 1; the plume outside expands a little past it.
      const double velocity = std::min(std::abs(flow) / o.endArea, 1.1 * exhaustSound_);
      o.velocity += 0.003 * (velocity - o.velocity);
      // Lighthill's eighth power fades out near the speed of sound outside: from about
      // 300 m/s up this stays within 2 dB of Stone's correlation abeam.
      const double strength = 0.0065 * exhaustDensity_ * square(square(velocity)) * o.endDiameter / (square(kSoundSpeed) + 1.3 * square(velocity));
      const double hiss = o.hiss.tick(rng_) * strength * spec_.turbulence;

      // Rich exhaust goes on burning where it meets air. From a stub that is a
      // rasp with every puff, for mixing sets the pace and grows as speed
      // squared; a collector evens it out. Leaner at power, so less of it.
      double flame = 0.0;
      if (spec_.afterburn > 0.0) {
        const double out = std::max(0.0, flow) / 0.3;
        o.breath += 0.0005 * (out - o.breath);
        o.flareShown = flushed(o.flareShown + (o.tail.empty() ? 0.02 : 0.0005) * (o.flare - o.flareShown));
        // Behind a shut throttle the gas in the pipe mostly sloshes to and fro.
        const double puff = o.tail.empty() ? square(out) : std::min(o.breath, 2.5 * o.burntGas);
        flame = spec_.afterburn * std::max(0.2, 1.0 - 1.4 * loadFraction_) * o.flareShown * puff * o.flame.tick(rng_);
      }

      o.air.push(pulse + hiss + flame);
      const double sound = o.air.read(o.airDelay);
      const double direct = outletDirect_[i] * spinModulation(i);
      total += direct * sound + 0.5 * (1.0 - direct) * o.shadow.low(sound);
    }
    return exhaustTop_.low(total) * spec_.exhaustLevel;
  }

  // On a rotary the open exhaust ports orbit with the cylinders.
  double spinModulation(std::size_t outlet) const {
    if (!spec_.rotary) return 1.0;
    const double phase = propAngle_ - kTwoPi * static_cast<double>(outlet) / static_cast<double>(outlets_.size());
    return 0.75 + 0.35 * std::cos(phase) * std::abs(aspect_.toListener.y);
  }

  void scatterCollector(Outlet& o) {
    double weighted = o.tail.front().area() * o.tail.front().atNear;
    double areas = o.tail.front().area();
    for (int c : o.cylinders) {
      const Duct& r = runners_[static_cast<std::size_t>(c)];
      weighted += r.area() * r.atFar;
      areas += r.area();
    }
    const double junction = 2.0 * weighted / areas;
    for (int c : o.cylinders) {
      Duct& r = runners_[static_cast<std::size_t>(c)];
      r.sendBackward(junction - r.atFar);
    }
    o.tail.front().sendForward(junction - o.tail.front().atNear);
  }

  static void scatterStep(Duct& a, Duct& b) {
    const double junction = 2.0 * (a.area() * a.atFar + b.area() * b.atNear) / (a.area() + b.area());
    a.sendBackward(junction - a.atFar);
    b.sendForward(junction - b.atNear);
  }

  double intake(double flow) {
    const double pulse = kAirDensity / (4.0 * kPi) * (flow - lastIntake_) * kSampleRate;
    lastIntake_ = flow;
    const double sound = 0.30 * intakeTone_.lowpass(pulse) * spec_.intakeLevel;

    if (spec_.superchargerRatio > 0.0) {
      const double impeller = omega_ * spec_.superchargerRatio;
      superchargerPhase_ += impeller * kDt;
      if (superchargerPhase_ > kTwoPi) superchargerPhase_ -= kTwoPi;
      whineDrift_ += 0.0004 * (rng_.white() - whineDrift_);
    }
    return sound;
  }

  double mechanical(double pressureStep) {
    // Combustion kicks the structure, valves tick, bearings and gears hiss.
    tappet_ = flushed(0.979 * tappet_);  // a valve chatters on its seat for a millisecond
    // A big piston pushes harder than a small one at the same pressure.
    const double drive = 6.0e-4 * pistonArea_ / 0.0133 * pressureStep + (30.0 * tappet_ + 2.5 * speedFraction_) * rng_.white();
    double sound = 0.0;
    static constexpr std::array<double, 5> gains = {0.3, 1.0, 0.9, 0.7, 0.4};
    for (std::size_t i = 0; i < modes_.size(); ++i) sound += gains[i] * modes_[i].process(drive);

    if (spec_.reductionTeeth > 0) {
      gearPhase_ += omega_ * spec_.reductionTeeth * kDt;
      if (gearPhase_ > kTwoPi) gearPhase_ -= kTwoPi;
    }
    if (phase_ == Phase::Starting || cartridge_ + pinion_ > 1e-4) sound += starterSound();
    return sound * spec_.mechanicalLevel;
  }

  // The blower: its impeller blades, the long ones among them, and the shaft.
  void addWhine(std::span<StemFrame> out) const {
    Block half, cosine, sine, shaft, unused;
    for (std::size_t n = 0; n < kBlock; ++n) half[n] = 0.5 * spec_.superchargerVanes * impellerAngles_[n];
    cosSin(half, cosine, sine);
    cosSin(impellerAngles_, unused, shaft);
    static const double cosLate = std::cos(1.0), sinLate = std::sin(1.0);
    for (std::size_t n = 0; n < out.size(); ++n) {
      const double late = sine[n] * cosLate + cosine[n] * sinLate;
      out[n][Stem::Inlet] += whine_[n] * (0.55 * 2.0 * sine[n] * cosine[n] + 0.35 * late + 0.25 * shaft[n]);
    }
  }

  void addGears(std::span<StemFrame> out) const {
    Block cosine, sine;
    cosSin(gearAngles_, cosine, sine);
    const double level = 0.10 * speedFraction_ * (0.3 + loadFraction_) * spec_.mechanicalLevel;
    for (std::size_t n = 0; n < out.size(); ++n) out[n][Stem::Mechanical] += level * sine[n] * (1.0 + 0.8 * cosine[n]);
  }

  double starterSound() {
    double sound = 0.0;
    pinion_ += 0.004 * ((starterEngaged_ ? 1.0 : 0.0) - pinion_);
    if (spec_.starter == StarterKind::Electric) {
      // Pinion on the ring gear; the pitch sags into every compression.
      // Slack and torque ripple keep the note from ever standing still.
      starterSlack_ += 0.0006 * (rng_.white() - starterSlack_);
      // An engine that has caught outruns the motor, which stays at its top speed.
      const double top = 1.35 * spec_.crankingRpm * kTwoPi / 60.0;
      starterPhase_ += std::min(std::abs(omega_), top) * spec_.starterTeeth * (1.0 + 2.5 * starterSlack_) * kDt;
      const double grit = rng_.range(0.0, 1.7);
      sound += spec_.starterLevel * pinion_ * grit * (std::sin(starterPhase_) + 0.6 * std::sin(2.0 * starterPhase_) + 0.35 * std::sin(3.0 * starterPhase_ + 0.7));
    }
    if (starterPhase_ > kTwoPi) starterPhase_ = std::fmod(starterPhase_, kTwoPi);
    if (cartridge_ > 0.001) sound += 30.0 * square(cartridge_) * cartridgeTone_.low(rng_.white());
    return sound;
  }

  PistonSpec spec_;
  Rng rng_;
  Propeller propeller_;

  double pistonArea_ = 0, crankRadius_ = 0, rod_ = 0, sweptVolume_ = 0, sweptTotal_ = 0, clearance_ = 0;
  double exhaustArea_ = 0, intakeArea_ = 0;
  double propCoeff_ = 0, ratedOmega_ = 1;

  std::vector<Cylinder> cylinders_;
  std::vector<Duct> runners_;
  std::vector<Outlet> outlets_;
  std::array<double, 32> outletDirect_{};
  double probeTemp_ = kAmbient;  // what the EGT gauge shows, K
  double exhaustTemp_ = 700, exhaustSound_ = 520, exhaustDensity_ = 0.5;
  OnePole exhaustTop_{9000.0};

  Phase phase_ = Phase::Off;
  double restTime_ = 0, stalled_ = 0;
  bool automatic_ = false, starter_ = false, fuel_ = false;
  double cranked_ = 0;   // s since the starter was engaged
  double turned_ = 0;    // crank turns since then
  double awake_ = 0;     // share of the cylinders that have come to life
  double richness_ = 0;  // fuel in the intake, 1 = a proper mixture
  long long firings_ = 0;
  double alive_ = 0;     // 0..1, cylinders have been firing in the last half second
  Advice fault_ = Advice::None;  // why the last attempt came to nothing
  double lever_ = 0, load_ = 1, mixture_ = 0;
  double idleTrim_ = 0.07e5, powerTrim_ = 0;  // Pa, what the feed-forward misses
  bool starterEngaged_ = false, ignitionCut_ = false, primed_ = false;
  double cartridge_ = 0, pinion_ = 0;
  OnePole cartridgeTone_{700.0};

  double crank_ = 0;  // degrees, 0..720
  double omega_ = 0, omegaSmooth_ = 0, propAngle_ = 0;
  double manifold_ = kAtmosphere, portPressure_ = kAtmosphere, chargeTemp_ = kManifoldTemp, loadFraction_ = 0, speedFraction_ = 0, overrun_ = 0;
  Aspect aspect_;

  double lastIntake_ = 0, superchargerPhase_ = 0, whineDrift_ = 0;
  Svf intakeTone_;
  double whineLevel_ = 0;  // Pa
  // What turned how far during this block, for the tones.
  Block propAngles_{}, gearAngles_{}, impellerAngles_{}, whine_{};
  double tappet_ = 0, gearPhase_ = 0, starterPhase_ = 0, starterSlack_ = 0;
  std::array<Biquad, 5> modes_;
};

}  // namespace

std::unique_ptr<Engine> makePistonEngine(const PistonSpec& spec, std::uint64_t seed) {
  return std::make_unique<PistonEngine>(spec, seed);
}

}  // namespace aero
