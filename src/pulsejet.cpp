#include "pulsejet.hpp"

#include "duct.hpp"
#include "jet_noise.hpp"

namespace aero {
namespace {

constexpr double kCv = kGasR / (kGamma - 1.0);
constexpr double kCp = kCv + kGasR;
constexpr double kAirTemp = 288.0;

class Pulsejet final : public Engine {
 public:
  Pulsejet(const PulsejetSpec& spec, std::uint64_t seed) : spec_(spec), rng_(seed), pipe_(spec.pipeLength, spec.pipeDiameter), wander_(2.0, rng_), jet_({spec.pipeDiameter, 600.0, spec.gasTemperature}, 0.0, rng_) {
    area_ = kPi / 4.0 * square(spec.pipeDiameter);
    mass_ = kAtmosphere * spec.chamberVolume / (kGasR * temperature_);
    clatterModes_[0].bandpass(820.0, 5.0);
    clatterModes_[1].bandpass(1900.0, 6.0);
    clatterModes_[2].bandpass(3600.0, 6.0);
    air_.set(3200.0, 0.8);
    flicker_.set(350.0, 0.4);
    heatPipe();
  }

  // The ground crew: air and spark on, a moment later the fuel.
  void start() override {
    if (phase_ == Phase::Running || automatic_) return;
    if (phase_ != Phase::Starting) fuelOpen_ = false;
    setStarter(true);
    automatic_ = true;
  }
  void stop() override {
    automatic_ = starter_ = fuelOpen_ = false;
    if (phase_ != Phase::Off && phase_ != Phase::Stopping) phase_ = Phase::Stopping, clock_ = 0.0;
  }
  void setStarter(bool on) override {
    automatic_ = false;
    if (phase_ == Phase::Running) return;
    if (on && !starter_) phase_ = Phase::Starting, clock_ = 0.0;
    starter_ = on;
  }
  void setFuel(bool on) override {
    automatic_ = false;
    fuelOpen_ = on;
    if (!on && phase_ == Phase::Running) phase_ = Phase::Stopping, clock_ = 0.0;
  }
  void settle(double throttle, double airspeed) override {
    setThrottle(throttle);
    phase_ = Phase::Running;
    automatic_ = starter_ = false;
    fuelOpen_ = true;
    pipeTemperature_ = spec_.gasTemperature;
    fuel_ = 1.0;
    sinceLit_ = 0.0;
    std::array<StemFrame, kBlock> scratch;
    Aspect aspect;
    aspect.airspeed = airspeed;
    for (int i = 0; i < static_cast<int>(1.0 * kSampleRate / kBlock); ++i) process(scratch, aspect);
  }

  bool crackles() const override { return true; }  // steep enough to form shocks on the way

  void process(std::span<StemFrame> out, const Aspect& aspect) override {
    const double dt = static_cast<double>(out.size()) * kDt;
    // Petrol sprayed into a tube with no flame in it collects there.
    const bool flame = sinceLit_ < 0.2;
    if (fuelOpen_ && !flame) puddle_ = std::min(3.0, puddle_ + dt);
    else puddle_ *= std::exp(-dt / (flame ? 0.15 : 20.0));
    if (phase_ == Phase::Off) {
      std::fill(out.begin(), out.end(), StemFrame{});
      pipeTemperature_ += (300.0 - pipeTemperature_) * smoothingCoeff(20.0, dt);
      return;
    }
    clock_ += dt;
    if (automatic_ && clock_ > kAirFirst) fuelOpen_ = true;
    if (phase_ == Phase::Starting) {
      // Air and spark can go once the walls are hot enough to light each charge.
      if (fuelOpen_ && flame && warmth() > 0.6) {
        phase_ = Phase::Running;
        automatic_ = starter_ = false;
      } else if (!starter_ && !flame) {
        phase_ = Phase::Stopping;
        clock_ = 0.0;
      }
    }
    if (phase_ == Phase::Running && sinceLit_ > 0.5) phase_ = Phase::Stopping, clock_ = 0.0;
    // Fuel back on before the walls have cooled: the next charge lights by itself.
    if (phase_ == Phase::Stopping && fuelOpen_ && flame) phase_ = Phase::Starting;
    if (phase_ == Phase::Stopping && clock_ > 1.5) {
      phase_ = Phase::Off;
      sinceLit_ = 1.0;
      peak_ = peakShown_ = 1.0;
    }
    // The fuel valve has little authority: too lean and the flame goes out.
    const double wanted = fuelOpen_ ? lerp(0.72, 1.0, throttle_) : 0.0;
    fuel_ += (wanted - fuel_) * smoothingCoeff(fuelOpen_ ? 0.4 : 0.05, dt);
    if (phase_ == Phase::Off) fuel_ = 0.0;
    pipeTemperature_ += ((fuel_ > 0.3 && sinceLit_ < 0.2 ? spec_.gasTemperature : 350.0) - pipeTemperature_) * smoothingCoeff(5.0, dt);
    heatPipe();
    ram_ = kAtmosphere + 0.5 * kAirDensity * square(aspect.airspeed);

    // Seen from the side, the near lip of a wide mouth is heard before the far one, and
    // short waves cancel (a piston in a tube). Towards the axis they do so less, up to a
    // limit (an estimate): behind, the hot jet bends the shortest away from its axis, and
    // in front the grid is in their way. Round the lip still less gets through.
    const double x = aspect.toListener.x, across = std::sqrt(std::max(0.0, 1.0 - x * x));
    const auto beam = [&](double ahead, double diameter) {  // ahead: cosine off the mouth's own axis
      const double edgeOn = 1.62 * kSoundSpeed / (kPi * diameter);
      return ahead > 0.0 ? edgeOn / std::max(across, 0.3) : edgeOn / (1.0 - 0.6 * ahead);
    };
    mouth_.set(beam(-x, spec_.pipeDiameter), 0.6);
    grid_.set(beam(x, kGridDiameter), 0.6);
    // Tail pipe and valve grid are metres apart, so off the beam one is heard before the other.
    const double apart = 0.5 * (spec_.pipeLength + kChamberLength) / kSoundSpeed * kSampleRate;
    tailLag_.to(kMiddle + x * apart);
    frontLag_.to(kMiddle - x * apart);
    if (!placed_) tailLag_.jump(tailLag_.target()), frontLag_.jump(frontLag_.target()), placed_ = true;
    // Each puff rolls up into a ring that goes on churning after the pipe has fallen
    // silent. Its noise is that of a steady jet as fast, taken puff by puff.
    churn_ = flushed(std::max(blast_, churn_ * kDieDown));
    blast_ = 0.0;
    jet_.update({{spec_.pipeDiameter, std::max(churn_, 1.0), pipeTemperature_}, aspect.airspeed, std::acos(std::clamp(x, -1.0, 1.0)) * 180.0 / kPi, 0.0}, rng_);
    looseness_ = std::exp(0.05 * wander_.step(rng_));

    for (StemFrame& frame : out) {
      frame = StemFrame{};
      tick(frame);
    }
  }

  Telemetry telemetry() const override {
    Telemetry t;
    t.phase = phase_;
    t.starter = starter_;
    t.fuel = fuelOpen_;
    t.automatic = automatic_;
    t.advice = advice();
    const double pulse = sinceLit_ < 0.2 ? pulseHz_ : 0.0;
    t.add({"PULSE", "Hz", pulse, pulse / 60.0});
    t.add({"PEAK", "atm", peakShown_, peakShown_ / 3.0});
    t.add({"PIPE", "C", pipeTemperature_ - 273.0, (pipeTemperature_ - 273.0) / 1000.0});
    t.add({"FUEL", "%", fuel_ * 100.0, fuel_});
    return t;
  }

 private:
  // Flaps of quarter-millimetre steel (estimates): kg/m2, m, and Pa/m of the spring.
  static constexpr double kFlapWeight = 2.0, kFlapTravel = 0.0045, kFlapSpring = 6e5;
  static constexpr double kAirFirst = 1.0;  // s of air and spark before the fuel
  static constexpr double kBurn = 0.0025;   // s, sets the height of the pressure peak

  double warmth() const { return clamp01((pipeTemperature_ - 350.0) / (spec_.gasTemperature - 350.0)); }

  Advice advice() const {
    const bool flame = sinceLit_ < 0.2;
    switch (phase_) {
      case Phase::Running: return Advice::Idle;
      case Phase::Off: return fuelOpen_ ? Advice::NoStarter : Advice::Rest;
      case Phase::Stopping: return Advice::None;
      default: break;
    }
    if (!fuelOpen_) return clock_ < 0.8 * kAirFirst ? Advice::Wait : Advice::FuelNow;
    return flame ? Advice::Climbing : Advice::Lighting;
  }

  void heatPipe() {
    sound_ = std::sqrt(kGamma * kGasR * pipeTemperature_);
    density_ = kAtmosphere / (kGasR * pipeTemperature_);
    pipe_.setGas(sound_, density_);
    lip_.setCutoff(0.8 * sound_ / (kPi * spec_.pipeDiameter));
  }

  void tick(StemFrame& out) {
    pipe_.listen();
    const double volume = spec_.chamberVolume;
    double energy = 0.0;
    double drawn = 0.0;  // kg/s through the flaps

    // Chamber to pipe: always open, so flow and launched wave settle together. Gas on
    // its way out starts from rest, and its dynamic pressure is lost to the wave.
    const double impedance = sound_ / area_;  // Pa per kg/s
    const double hold = impedance + kGamma * kGasR * temperature_ * kDt / volume;
    const double push = pressure_ - kAtmosphere - 2.0 * pipe_.atNear;
    const double inertia = 0.5 / (density_ * square(area_));
    const double flow = push > 0.0 ? (std::sqrt(square(hold) + 4.0 * inertia * push) - hold) / (2.0 * inertia) : push / hold;
    pipe_.sendForward(pipe_.atNear + impedance * flow);
    const double moved = std::abs(flow) * kDt;
    if (flow > 0.0) {
      energy -= moved * (kCp - kCv) * temperature_;
      fresh_ = flushed(fresh_ * (1.0 - moved / mass_));
      mass_ -= moved;
    } else {
      energy += moved * (kCp * pipeTemperature_ - kCv * temperature_);
      mass_ += moved;
    }

    // Spring-steel flaps, sucked open and blown shut. They weigh something, so for a
    // millisecond or two the blast still finds them open and puffs out at the front,
    // until they slam and cut it off.
    const double suction = ram_ - pressure_;
    if (fuel_ > 0.02) {
      flapSpeed_ += (suction - kFlapSpring * flap_) / kFlapWeight * kDt;
      flap_ += flapSpeed_ * kDt;
      if (flap_ > kFlapTravel) flap_ = kFlapTravel, flapSpeed_ = 0.0;
      if (flap_ < 0.0) {
        clatter_ = std::max(clatter_, std::min(1.0, -flapSpeed_ / 8.0));
        flap_ = flapSpeed_ = 0.0;
      }
    } else {
      flap_ = flapSpeed_ = 0.0;
    }
    if (flap_ > 0.0) {
      const bool in = suction > 0.0;
      const double gas = kGasR * (in ? kAirTemp : temperature_);
      const double k2 = 2.0 * square(spec_.valveArea * flap_ / kFlapTravel) * (in ? ram_ : pressure_) / gas;
      const double b = 0.5 * k2 * kGamma * gas * kDt / volume;
      drawn = (std::sqrt(b * b + k2 * std::abs(suction)) - b) * (in ? 1.0 : -1.0);
      const double breath = drawn * kDt;
      energy += in ? breath * (kCp * kAirTemp - kCv * temperature_) : breath * (kCp - kCv) * temperature_;
      fresh_ += in ? breath : breath * fresh_ / mass_;
      mass_ += breath;
    }

    combust(energy);
    energy -= (temperature_ - 600.0) * 150.0 * 1.2 * kDt;  // red-hot sheet steel
    temperature_ = std::clamp(temperature_ + energy / (mass_ * kCv), 250.0, 3000.0);
    pressure_ = mass_ * kGasR * temperature_ / volume;
    peak_ = std::max(peak_, pressure_ / kAtmosphere);

    // Tail pipe mouth. Once the gas leaves at the speed of sound, nothing outside can
    // hurry it any more.
    const double mach = std::min(1.0, std::abs(velocity_) / sound_);
    const double free = -(1.0 - 0.5 * mach) / (1.0 + 0.5 * mach) * 0.97 * lip_.low(pipe_.atFar);
    const double back = std::max(free, pipe_.atFar - density_ * square(sound_));
    pipe_.sendBackward(back);
    const double velocity = (pipe_.atFar - back) / (density_ * sound_);
    const double pulse = kAirDensity / (4.0 * kPi) * (velocity - velocity_) * area_ * kSampleRate;
    velocity_ = velocity;
    tail_.push(mouth_.lowpass(pulse));
    out[Stem::Exhaust] = tail_.read(tailLag_.tick());
    // The grid swallows air in gulps, each cut short as the flaps slam.
    front_.push(-grid_.lowpass((drawn - drawn_) * kSampleRate / (4.0 * kPi)));
    drawn_ = drawn;
    out[Stem::Inlet] = front_.read(frontLag_.tick());

    blast_ = std::max(blast_, velocity);
    out[Stem::Jet] = jet_.tick(rng_);

    clatter_ = flushed(0.985 * clatter_);
    double strike = 9.0 * clatter_ * clatter_ * rng_.white();
    // The trolley: compressed air through three nozzles, and a buzzing coil.
    trolley_ = flushed(trolley_ + ((starter_ ? 1.0 : 0.0) - trolley_) * 0.0004);
    double trolley = 0.0;
    if (trolley_ > 1e-4) {
      coil_ += 90.0 * kDt;
      if (coil_ >= 1.0) coil_ -= 1.0, snap_ = rng_.range(0.6, 1.0);
      snap_ = flushed(0.96 * snap_);
      trolley = trolley_ * (0.9 * air_.tick(rng_) + 0.5 * snap_ * rng_.white());
    }
    out[Stem::Mechanical] = trolley + clatterModes_[0].process(strike) + 0.8 * clatterModes_[1].process(strike) + 0.5 * clatterModes_[2].process(strike);
  }

  void combust(double& energy) {
    sinceLit_ += kDt;
    const double fraction = fresh_ / mass_;
    // Something has to light the charge: the plug, or walls that glow.
    if (!burning_ && fuel_ > 0.3 && fraction > trigger_ && (starter_ || warmth() > 0.5)) {
      // The blast leaves, returns as suction, leaves again and only then comes
      // back as the compression that lights the next charge: four pipe lengths.
      // Ram air fills the chamber between pulses, but only part of the way.
      const bool waveIsBack = pressure_ > 0.97 * lerp(kAtmosphere, ram_, 0.8) && pressure_ > lastPressure_ && sinceLit_ > 3.0 * spec_.pipeLength / sound_;
      const bool spark = sinceLit_ > (phase_ == Phase::Starting ? sparkGap_ : 0.05);
      if (waveIsBack || spark) {
        burning_ = true;
        // The pump keeps up with a charge drawn in at rest; ram air on top makes it leaner.
        richness_ = std::min(1.0, spec_.pumpedFor / fresh_);
        // Every charge is mixed a little differently: a poor one burns less, and slower.
        const double mix = rng_.gauss();
        const double ragged = 0.1 * lerp(2.0, 1.0, clamp01((fuel_ - 0.7) / 0.3));  // worse when lean
        batch_ = lit_ = fresh_ * std::clamp(1.0 - ragged * (1.0 - mix), 0.4, 1.0);
        if (sinceLit_ > 0.0) pulseHz_ += 0.15 * (1.0 / sinceLit_ - pulseHz_);
        sinceLit_ = burnTime_ = 0.0;
        peakShown_ = peak_;
        peak_ = 1.0;
        burnConstant_ = kBurn * std::exp(-1.5 * ragged * mix);
        trigger_ = rng_.range(0.10, 0.22);
        sparkGap_ = rng_.range(0.03, 0.16);
      }
    }
    lastPressure_ = pressure_;
    if (!burning_) return;
    burnTime_ += kDt;
    // Only the charge aboard at ignition burns; what the flaps let in meanwhile
    // waits for the next pulse, or ram air would feed a steady flame.
    batch_ = std::min(batch_, fresh_);
    const double flame = std::max(0.0, 1.0 + 0.3 * flicker_.tick(rng_));  // turbulent, so it flickers
    const double burnt = batch_ * std::min(1.0, flame * smoothstep(0.0, 1.8 * kBurn, burnTime_) * kDt / burnConstant_);
    batch_ -= burnt;
    fresh_ -= burnt;
    energy += burnt * spec_.chargeHeat * richness_ * fuel_ * looseness_ * (1.0 + 0.5 * puddle_);
    if (batch_ < 0.02 * lit_) burning_ = false;
  }

  PulsejetSpec spec_;
  Rng rng_;
  Duct pipe_;
  Drift wander_;
  double area_ = 0.1;

  Phase phase_ = Phase::Off;
  bool starter_ = false, fuelOpen_ = false, automatic_ = false;
  double clock_ = 0.0, fuel_ = 0.0;  // the flow, which follows the valve
  double puddle_ = 0.0;              // s of fuel lying in the tube
  double pipeTemperature_ = 420.0, sound_ = 600.0, density_ = 0.4, ram_ = kAtmosphere;

  double pressure_ = kAtmosphere, temperature_ = 300.0, mass_ = 0.3, fresh_ = 0.1, batch_ = 0.0, lit_ = 0.0, richness_ = 1.0;
  bool burning_ = false;
  double flap_ = 0.0, flapSpeed_ = 0.0;  // m, m/s
  double sinceLit_ = 1.0, burnTime_ = 0.0, burnConstant_ = kBurn, trigger_ = 0.1, sparkGap_ = 0.05, lastPressure_ = kAtmosphere;
  double looseness_ = 1.0;
  double velocity_ = 0.0, pulseHz_ = 0.0, peak_ = 1.0, peakShown_ = 1.0;

  OnePole lip_;
  Svf mouth_, grid_;
  static constexpr double kGridDiameter = 0.55, kChamberLength = 0.6;  // m (estimates)
  static constexpr double kMiddle = 300.0;                             // samples: more than half the engine's length
  DelayLine tail_{2.0 * kMiddle}, front_{2.0 * kMiddle};
  Ramp tailLag_, frontLag_;
  bool placed_ = false;
  double drawn_ = 0.0;  // kg/s through the flaps, a sample ago
  BandNoise flicker_;
  JetNoise jet_;
  const double kDieDown = std::exp(-kBlock * kDt / 0.015);
  double blast_ = 0.0, churn_ = 0.0;
  double clatter_ = 0.0, trolley_ = 0.0, coil_ = 0.0, snap_ = 0.0;
  BandNoise air_;
  std::array<Biquad, 3> clatterModes_;
};

}  // namespace

std::unique_ptr<Engine> makePulsejet(const PulsejetSpec& spec, std::uint64_t seed) { return std::make_unique<Pulsejet>(spec, seed); }

}  // namespace aero
