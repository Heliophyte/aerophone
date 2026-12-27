#include "turbine.hpp"

#include <stdexcept>

namespace aero {
namespace {

constexpr double kCoolEnough = 200.0;  // C, exhaust temperature below which crews try again

// -------------------------------------------------- compressor/turbine lines

// A blade-passing line of finite width: a carrier on the spool phase with
// complex, band-limited amplitude noise.
class ToneLine {
 public:
  ToneLine(const ToneSpec& spec, Rng& rng) : spec_(spec), real_(1.0, rng), imag_(1.0, rng) {}
  const ToneSpec& spec() const { return spec_; }

  void update(double hz, double fraction, double angle, Rng& rng, double gain = 1.0) {
    double beam = 0.6 * gain;
    if (spec_.facing == Facing::Forward) beam = gain * inletBeam(angle);
    if (spec_.facing == Facing::Rearward) beam = gain * aftBeam(angle);
    updateAt(hz, splToPa(spec_.db) * std::pow(fraction, 2.6) * beam, rng);
  }

  void updateAt(double hz, double level, Rng& rng) {
    const double width = std::max(0.8, spec_.spread * hz);
    real_.set(width);
    imag_.set(width);
    if (hz > 0.42 * kSampleRate) level = 0.0;
    // Even clean compressor lines breathe by half their level (recordings show
    // near-Rayleigh envelopes); only the rate of wandering differs.
    constexpr double steady = 0.55;
    const double wander = std::sqrt(1.0 - steady * steady);
    cosAmp_.to(level * (std::numbers::sqrt2 * steady + wander * real_.step(rng)));
    sinAmp_.to(level * wander * imag_.step(rng));
    step_ = kTwoPi * hz * kDt;
  }
  void addTo(Block& out) {
    if (!cosAmp_.silent() || !sinAmp_.silent()) {
      Block cosine, sine;
      cosSin(phase_ + step_, step_, cosine, sine);
      const Block a = cosAmp_.block(), b = sinAmp_.block();
      for (std::size_t n = 0; n < kBlock; ++n) out[n] += a[n] * cosine[n] + b[n] * sine[n];
    }
    phase_ = std::fmod(phase_ + kBlock * step_, kTwoPi);
  }

 private:
  ToneSpec spec_;
  Drift real_, imag_;
  Ramp cosAmp_, sinAmp_;
  double phase_ = 0.0, step_ = 0.0;
};

// ------------------------------------------------------------------ engine

class TurbineEngine final : public ShaftEngine {
 public:
  TurbineEngine(const TurbineSpec& spec, std::uint64_t seed)
      : spec_(spec), rng_(seed), startRng_(seed * 7919 + 13), core_(spec.start, checked(spec).line.front().high, 0.7 * spec.rundownSeconds, rng_.range(0.85, 1.15)), rumbleSwell_(3.0, rng_), howlDrift_(1.2, rng_), hunt_(0.08, rng_) {
    if (spec_.fan) fan_.emplace(*spec_.fan, spec_.lowRpm / 60.0, rng_);
    for (const ToneSpec& t : spec_.tones) tones_.emplace_back(t, rng_);
    if (spec_.startGrowlDb > 0.0 && spec_.fan) growl_.emplace(ToneSpec{.spread = 0.008}, rng_);
    for (const double order : spec_.starterOrders)
      if (order > 0.0) whines_.emplace_back(ToneSpec{.order = order, .db = spec_.starterToneDb, .facing = Facing::AllRound}, startRng_);
    // The rows behind the first carry more and more blades: 38, 53, 60, 68 in a CFM56.
    const auto front = std::find_if(spec_.tones.begin(), spec_.tones.end(), [&](const ToneSpec& t) { return coreRow(t); });
    if (front != spec_.tones.end())
      for (const auto& [ratio, below] : {std::pair{53.0 / 38.0, 3.0}, {60.0 / 38.0, 5.0}, {68.0 / 38.0, 7.0}})
        rows_.emplace_back(ToneSpec{.order = std::round(front->order * ratio), .db = front->db - below}, startRng_);
    // Choked slots about a centimetre wide, or else brushes and gear teeth.
    const double hissHz = spec_.starterAirDb > 0.0 ? 6000.0 : 2500.0;
    starterHiss_.set(hissHz, 0.5), starterRush_.set(0.12 * hissHz, 0.5);
    if (spec_.fan && spec_.fan->bypassDuct > 0.0) {
      // Below this speed, in turns a second, its weight drags a fan blade across its
      // slot, although its spin still presses it outwards (friction 0.3, estimate;
      // it differs from blade to blade, see hangs()).
      bladesHang_ = std::sqrt(9.81 / (0.3 * 0.275 * spec_.fan->diameter)) / kTwoPi;
      for (int i = 0; i < spec_.fan->blades; ++i) loose_.push_back(std::pow(startRng_.uniform(), 3.0));
    }
    for (std::size_t i = 0; i < spec_.jets.size(); ++i) {
      jets_.emplace_back(spec_.jets[i], i == 0 && spec_.reheat ? spec_.reheat->velocity : 0.0, rng_);
    }
    // Sound power to pressure at 1 m, averaged over all directions.
    coreLevel_ = splToPa(corePowerLevelDb(spec_.core) - spec_.core.muffling - 11.0);
    if (spec_.propeller) propeller_.emplace(*spec_.propeller, seed * 31 + 7);
    speedTrim_ = 1.0 + 0.005 * rng_.bipolar();  // governors never agree exactly
  }

  void start() override {
    if (phase_ == Phase::Running || automatic_) return;
    if (!core_.lit()) fuel_ = false;
    early_ = false;
    starter_ = automatic_ = true;
    dwell_ = 0.0;
  }
  void stop() override {
    starter_ = fuel_ = automatic_ = false;
    if (phase_ != Phase::Off) phase_ = Phase::Stopping;
  }
  void setStarter(bool on) override {
    automatic_ = false;
    starter_ = on && phase_ != Phase::Running;
  }
  void setFuel(bool on) override {
    automatic_ = false;
    if (on && !fuel_) early_ = !core_.lit() && core_.speed() < 0.9 * spec_.start.fuelOn;
    fuel_ = on;
    if (!on && phase_ == Phase::Running) phase_ = Phase::Stopping;
  }
  void settle(double throttle, double airspeed) override {
    setThrottle(throttle);
    phase_ = Phase::Running;
    starter_ = automatic_ = false;
    fuel_ = true;
    progress_ = throttle_;
    now_ = pointAt(progress_);
    leftover_ = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    core_.settle(now_.high, exhaustAt(progress_));
    reheat_ = reheatWanted_ && spec_.reheat ? 1.0 : 0.0;
    std::array<StemFrame, kBlock> scratch;
    Aspect aspect;
    aspect.airspeed = airspeed;
    for (int i = 0; i < 40; ++i) process(scratch, aspect);
    settled_ = true;
  }
  void setSpecial(bool on) override { reheatWanted_ = on && spec_.reheat.has_value(); }

  bool crackles() const override {
    return std::any_of(jets_.begin(), jets_.end(), [](const JetNoise& j) { return j.crackles(); });
  }

  double shaftSpeed() const override { return now_.shaft * speedTrim_; }
  double shaftPower() const override { return now_.power; }

  void process(std::span<StemFrame> out, const Aspect& aspect) override {
    // Let go early, the starter is still to be heard when the engine has stopped.
    if (phase_ == Phase::Off && !starter_ && starterSpin_ == 0.0) {
      std::fill(out.begin(), out.end(), StemFrame{});
      core_.step(static_cast<double>(out.size()) * kDt, false, fuel_);  // it goes on cooling
      return;
    }
    parked_ = aspect.airspeed < 5.0;
    // Only now is it known whether the aircraft stands still, and with it which
    // fan speeds are allowed.
    if (settled_) progress_ = allowedLever(throttle_), settled_ = false;
    advance(static_cast<double>(out.size()) * kDt);
    updateSources(aspect);
    addTones();
    for (std::size_t n = 0; n < out.size(); ++n) out[n] = tick(n);
    if (!propeller_) return;
    // The intake looks out through the propeller and is heard in the gaps between the
    // blade roots. Recorded turboprops idle with rows of lines a blade rate apart, the
    // first pair nearly as strong as the whine itself, and not with one pure tone. Blades
    // that stand still must not shut it for good, wherever they came to rest.
    constexpr double kSameEnergy = 1.912;  // 1 / rms of the squared cosine
    const Block propeller = propeller_->render(shaftAngle_);
    Block blade, cosine, sine;
    for (std::size_t n = 0; n < kBlock; ++n) blade[n] = spec_.propeller->blades * shaftAngle_[n] + 1.0;
    cosSin(blade, cosine, sine);
    for (std::size_t n = 0; n < out.size(); ++n) {
      out[n][Stem::Inlet] *= lerp(1.0, kSameEnergy * square(0.5 + 0.5 * cosine[n]), clamp01(2.0 * now_.shaft));
      out[n][Stem::Propeller] = propeller[n];
    }
  }

  Telemetry telemetry() const override {
    Telemetry t;
    t.phase = phase_;
    t.starter = starter_;
    t.fuel = fuel_;
    t.automatic = automatic_;
    t.advice = advice();
    t.early = early_;
    // Until it burns, a line on the dial shows where the fuel goes in.
    const double fullScale = oneSpool() ? 1.05 : 1.1;
    const double fuelMark = core_.lit() ? 0.0 : spec_.start.fuelOn / fullScale;
    if (!oneSpool()) t.add({"N1", "%", now_.low * 100.0, now_.low / 1.1});
    if (spec_.midRpm > 0.0) t.add({"N2", "%", now_.mid * 100.0, now_.mid / 1.1});
    t.add({coreDial(spec_), "%", now_.high * 100.0, now_.high / fullScale, fuelMark});
    const double scale = 1.15 * std::max(spec_.start.limit, spec_.start.full);
    t.add({spec_.start.gauge, "C", core_.temperature(), core_.temperature() / scale, phase_ == Phase::Running ? 0.0 : spec_.start.limit / scale});
    if (spec_.shaftRpm > 0.0) t.add({"PROP", "rpm", now_.shaft * spec_.shaftRpm, now_.shaft / 1.1});
    if (spec_.reheat) t.add({"REHEAT", "%", reheat_ * 100.0, reheat_});
    else t.add({spec_.shaftRpm > 0.0 ? "POWER" : "THRUST", "%", now_.power * 100.0, now_.power});
    return t;
  }

 private:
  static const TurbineSpec& checked(const TurbineSpec& spec) {
    if (spec.line.size() < 2) throw std::invalid_argument("turbine needs an operating line");
    return spec;
  }

  // A gas generator on one shaft: both columns of the operating line are the same.
  bool oneSpool() const { return spec_.fixedShaft || spec_.highRpm <= 0.0 || spec_.highRpm == spec_.lowRpm; }

  // A row of compressor blades on the shaft that the starter turns.
  bool coreRow(const ToneSpec& t) const { return t.facing == Facing::Forward && t.order > 10.0 && t.plusHigh == 0.0 && (t.spool == Spool::High || (oneSpool() && t.spool == Spool::Low)); }

  OperatingPoint pointAt(double u) const {
    const auto& l = spec_.line;
    std::size_t i = 1;
    while (i + 1 < l.size() && u > l[i].lever) ++i;
    const double t = clamp01((u - l[i - 1].lever) / (l[i].lever - l[i - 1].lever));
    const OperatingPoint& a = l[i - 1];
    const OperatingPoint& b = l[i];
    return {u, lerp(a.low, b.low, t), lerp(a.high, b.high, t), lerp(a.power, b.power, t), lerp(a.shaft, b.shaft, t), lerp(a.mid, b.mid, t)};
  }

  // Moves a lever position out of the fan's forbidden band, to the nearer edge.
  double allowedLever(double lever) const {
    if (!parked_ || spec_.keepOutTo <= 0.0) return lever;
    const double speed = pointAt(lever).low;
    if (speed <= spec_.keepOutFrom || speed >= spec_.keepOutTo) return lever;
    const double edge = speed - spec_.keepOutFrom < spec_.keepOutTo - speed ? spec_.keepOutFrom : spec_.keepOutTo;
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 30; ++i) {
      const double centre = 0.5 * (lo + hi);
      (pointAt(centre).low < edge ? lo : hi) = centre;
    }
    return lo;
  }

  // Exhaust temperature once it runs: accelerating takes extra fuel.
  double exhaustAt(double progress) const {
    return lerp(spec_.start.idle, spec_.start.full, std::pow(pointAt(progress).power, 0.7));
  }

  Advice advice() const {
    if (phase_ == Phase::Running) return Advice::Idle;
    // Fresh from full power it is hotter than any start may be, and none the worse for it.
    if (core_.hot() && (core_.lit() || core_.speed() < spec_.start.cutout)) return fuel_ ? Advice::Hot : starter_ ? Advice::Purge : core_.speed() > kReengage ? Advice::Coasting : Advice::Hot;
    if (core_.lit() && core_.hung()) return Advice::Hung;
    if (core_.lit()) return starter_ || core_.carriesItself() ? Advice::Climbing : Advice::StarterOut;
    if (fuel_ && !starter_ && core_.speed() < spec_.start.fuelOn) return Advice::NoStarter;
    if (fuel_) return core_.waiting() > 3.0 * spec_.start.lightSeconds ? Advice::NoLight : Advice::Lighting;
    if (!starter_) return phase_ == Phase::Off ? Advice::Rest : Advice::None;
    if (core_.wet() || core_.temperature() > kCoolEnough) return Advice::Purge;
    return core_.speed() < 0.97 * spec_.start.fuelOn ? Advice::Wait : Advice::FuelNow;
  }

  static constexpr double kReengage = 0.20;     // of full speed: above it a real starter would be wrecked
  static constexpr double kProperPuddle = 1.5;  // what may lie there when the fuel catches, 1 = as usual

  // What the crew, or a FADEC, does.
  void crew(double dt) {
    const double speed = core_.speed();
    if (starter_ && core_.lit() && speed >= spec_.start.cutout) starter_ = false;
    if (!automatic_) return;
    if (core_.hot() || core_.hung()) fuel_ = false;
    if (!fuel_) starter_ = true;  // to blow it out, and begin again
    const bool ready = speed < spec_.start.cutout && advice() == Advice::FuelNow;
    dwell_ = ready ? dwell_ + dt : 0.0;
    if (ready && dwell_ >= spec_.start.dwellSeconds) fuel_ = true;
  }

  void advance(double dt) {
    if (phase_ == Phase::Running) {
      // Cold spools answer slowly: surge margin limits fuel at low speed.
      const double target = allowedLever(throttle_);
      const double up = (0.28 + 1.6 * progress_) / (1.2 * spec_.spoolSeconds);
      const double down = (0.35 + 1.4 * progress_) / (1.0 * spec_.spoolSeconds);
      const double change = std::clamp((target - progress_) * 3.0 * dt, -down * dt, up * dt);
      progress_ += change;
      now_ = pointAt(progress_);
      const double fade = std::exp(-dt / 1.5);
      for (double OperatingPoint::*part : {&OperatingPoint::low, &OperatingPoint::high, &OperatingPoint::mid, &OperatingPoint::shaft, &OperatingPoint::power}) now_.*part += leftover_.*part *= fade;
      core_.runAt(now_.high, exhaustAt(progress_) + 60.0 * change / (up * dt), dt);
      roughness_ *= std::exp(-dt / 0.8);
    } else {
      crew(dt);
      core_.step(dt, starter_, fuel_);
      follow(dt);
      // A good light-off comes up softly: in a recording of a helicopter's turbine the
      // bass takes a second to swell and never overshoots. Only a puddle goes off with a bang.
      if (const double bang = core_.takeBang(); bang > 0.0) thump_ = 0.5 * std::max(0.0, bang - kProperPuddle);
      catching_ = core_.lit() ? catching_ + (1.0 - catching_) * smoothingCoeff(0.45, dt) : 0.0;
      // A stalled compressor coughs, once or twice a second and never in step.
      if (core_.stall() > 0.3 && (coughTimer_ -= dt) <= 0.0) {
        coughTimer_ = 0.12 - 0.5 * std::log(1.0 - 0.98 * rng_.uniform());
        thump_ = std::max(thump_, core_.stall() * rng_.range(0.5, 1.3));
      }
      const double climb = (core_.speed() - spec_.start.fuelOn) / (spec_.line.front().high - spec_.start.fuelOn);
      roughness_ += ((core_.lit() ? smoothstep(0.5, 0.0, climb) : 0.0) - roughness_) * smoothingCoeff(0.3, dt);
      phase_ = starter_ || core_.lit() ? Phase::Starting : Phase::Stopping;
      if (core_.lit() && core_.speed() >= spec_.line.front().high) {
        phase_ = Phase::Running;
        automatic_ = starter_ = early_ = false;
        progress_ = 0.0;
        // The other spools are still catching up.
        const OperatingPoint idle = pointAt(0.0);
        leftover_ = {0.0, now_.low - idle.low, now_.high - idle.high, now_.power - idle.power, now_.shaft - idle.shaft, now_.mid - idle.mid};
      } else if (phase_ == Phase::Stopping && now_.low < (bladesHang_ > 0.0 ? 0.0005 : 0.012) && std::max(now_.high, spec_.shaftRpm > 0.0 ? now_.shaft : 0.0) < 0.012) {
        phase_ = Phase::Off;
        now_ = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
      }
    }
    const bool burner = reheatWanted_ && phase_ == Phase::Running && progress_ > 0.93;
    if (phase_ != Phase::Running) reheat_ *= std::exp(-dt / 0.2);
    if (burner && reheat_ < 0.01) thump_ = 1.0;
    // The first ring of burners catches at once; the rest follow over two seconds.
    constexpr double kFirstRing = 0.35;
    if (!burner) reheat_ -= reheat_ * std::min(1.0, dt / 0.18);
    else if (reheat_ < kFirstRing) reheat_ = std::min(kFirstRing, reheat_ + dt * kFirstRing / 0.08);
    else reheat_ = std::min(1.0, reheat_ + dt * (1.0 - kFirstRing) / 2.0);
    thump_ = flushed(thump_ * std::exp(-dt / 0.16));
  }

  // Below idle: the core sets the pace and the other shafts follow in its breeze,
  // a faint one while it is only motoring. Left alone, they coast.
  void follow(double dt) {
    const OperatingPoint idle = spec_.line.front();
    const double motoring = square(std::min(1.0, core_.speed() / spec_.start.fuelOn));
    const double climb = core_.flame() * clamp01((core_.speed() - spec_.start.fuelOn) / (idle.high - spec_.start.fuelOn));
    const auto drive = [&](double& speed, double wanted, double coastSeconds, double bearings) {
      speed = std::max(0.0, speed * std::exp(-dt / coastSeconds) - bearings * dt);
      if (wanted > speed) speed += (wanted - speed) * smoothingCoeff(0.8, dt);
    };
    now_.high = core_.speed();
    drive(now_.low, idle.low * lerp(0.22 * motoring, 1.0, std::pow(climb, spec_.fanLag)), 1.2 * spec_.rundownSeconds, 0.0006);  // nothing hangs on it: the last to stop
    drive(now_.mid, idle.mid * lerp(0.22 * motoring, 1.0, climb * std::sqrt(climb)), 0.8 * spec_.rundownSeconds, 0.0);
    drive(now_.shaft, idle.shaft * smoothstep(0.12, 1.0, climb), 0.9 * spec_.rundownSeconds, 0.004);
    if (spec_.fixedShaft) now_.shaft = now_.high;
    if (oneSpool()) now_.low = now_.high;
    // Rich and rough just after light-off, then it cleans up.
    const double power = core_.lit() ? idle.power * core_.flame() * (0.35 + 0.65 * climb) : 0.0;
    now_.power += (power - now_.power) * smoothingCoeff(core_.lit() ? 0.1 : 0.25, dt);
  }

  void updateSources(const Aspect& aspect) {
    const double angle = std::acos(std::clamp(aspect.toListener.x, -1.0, 1.0)) * 180.0 / kPi;
    const double wander = 1.0 + 0.0012 * hunt_.step(rng_);
    const double lowHz = now_.low * wander * speedTrim_ * spec_.lowRpm / 60.0;
    const double midHz = now_.mid * wander * speedTrim_ * spec_.midRpm / 60.0;
    const double highHz = now_.high * (2.0 - wander) * speedTrim_ * spec_.highRpm / 60.0;
    const double coreHz = spec_.highRpm > 0.0 ? highHz : lowHz;
    lowStep_ = kTwoPi * lowHz * kDt;
    if (starterHeard()) updateStarter(coreHz, kBlock * kDt);
    const double shaftHz = now_.shaft * wander * speedTrim_ * spec_.shaftRpm / 60.0;
    shaftStep_ = kTwoPi * shaftHz * kDt;

    // Too slow to squeeze the air, a compressor runs with its front rows stalled.
    // Until they come to grips with it, near two thirds of idle speed, they are far
    // noisier than their speed suggests, and the rows behind them are heard as well.
    // Coasting down, with nothing to drive it, a compressor works too little for that.
    startGate_ += ((phase_ == Phase::Starting ? 1.0 : 0.0) - startGate_) * smoothingCoeff(0.2, kBlock * kDt);
    const double stalled = now_.high > 0.0 ? startGate_ * smoothstep(0.72, 0.52, now_.high / spec_.line.front().high) : 0.0;
    // The rows of a recorded JetRanger and Black Hawk, though, never come through.
    const bool shaft = spec_.shaftRpm > 0.0;
    const double hissGain = dbToGain(14.0 * stalled), rowGain = shaft ? 1.0 : hissGain;
    rowsHeard_ = !shaft && stalled > 0.001;
    if (rowsHeard_)
      for (ToneLine& t : rows_) t.update(t.spec().order * coreHz, now_.high, angle, startRng_, stalled * rowGain);

    if (fan_) fan_->update(lowHz, angle, aspect.airspeed / kSoundSpeed, rng_);
    for (ToneLine& t : tones_) {
      switch (t.spec().spool) {
        case Spool::Low: {
          const ToneSpec& s = t.spec();
          t.update(s.order * lowHz + s.plusHigh * highHz, s.plusHigh > 0.0 ? std::sqrt(now_.low * now_.high) : now_.low, angle, rng_, coreRow(s) ? rowGain : 1.0);
          break;
        }
        case Spool::Mid: t.update(t.spec().order * midHz, now_.mid, angle, rng_, rowGain); break;
        case Spool::High: t.update(t.spec().order * highHz, now_.high, angle, rng_, coreRow(t.spec()) ? rowGain : 1.0); break;
        case Spool::Shaft: t.update(t.spec().order * shaftHz, now_.shaft, angle, rng_); break;
      }
    }

    // Jet velocity follows thrust: F ~ V^2 for a fixed nozzle.
    const double drive = std::sqrt(std::max(0.0, now_.power));
    const double bypass = spec_.jets.size() > 1 ? spec_.jets[1].velocity * drive : 0.0;
    double abeam = 0.0;  // power of all streams
    for (std::size_t i = 0; i < jets_.size(); ++i) {
      JetNoise::State jet;
      jet.stream = spec_.jets[i];
      jet.stream.velocity *= drive;
      jet.angle = angle;
      // A bypass stream shields the core jet from still air.
      jet.outside = std::max(aspect.airspeed, i == 0 ? 0.6 * bypass : 0.0);
      if (i == 0) jet.shock = spec_.shockNoise;
      if (i == 0 && spec_.reheat && reheat_ > 0.0) {
        jet.stream.velocity = lerp(jet.stream.velocity, spec_.reheat->velocity, reheat_);
        jet.stream.diameter = lerp(jet.stream.diameter, spec_.reheat->diameter, reheat_);
        jet.stream.temperature = lerp(jet.stream.temperature, spec_.reheat->temperature, reheat_);
      }
      jets_[i].update(jet, rng_);
      abeam += square(splToPa(jetMixingDb(jet.stream, jet.stream.velocity, jet.outside, 90.0)));
    }
    // The jet's eddies brush the wing close above it, and its trailing edge speaks: a
    // bass that is heard below the wing, as strong as the jet straight down and, like the
    // sound of any trailing edge, stronger ahead. In the plane of the wing, where one
    // stands beside a parked aircraft, it cancels. (Straight down that is 3 dB more than
    // the jet alone. Vieira et al. 2022 quote 5; with those our fly-bys came out deeper
    // than recorded ones. Pitch and beam are estimates.)
    if (spec_.underWing) {
      const JetStream& outer = spec_.jets.back();
      const double below = square(std::min(0.0, aspect.toListener.z));
      wing_.setPeak(0.7 / 1.36 * std::max(1.0, outer.velocity * drive - 0.6 * aspect.airspeed) / outer.diameter);
      wingLevel_.to(std::sqrt(abeam * std::max(0.0, 1.0 + aspect.toListener.x) * 1.1 * below / (below + 0.1)));
    }

    // Combustor noise: a broad hump at 400 Hz that carries the engine at idle,
    // strongest towards the rear quarter.
    const double burning = core_.flame() * std::pow(std::max(0.02, now_.power), 0.8) * (phase_ == Phase::Starting ? catching_ : 1.0);
    const double swell = std::exp((0.12 + 0.12 * roughness_ + 0.4 * core_.stall()) * rumbleSwell_.step(rng_));
    const double rough = std::max(roughness_, core_.stall());
    // Stalled air clumps into a cell that lags behind the blades, at a little under
    // half their speed, and chokes the engine each time around.
    stallCell_ = std::fmod(stallCell_ + 0.45 * coreHz * kBlock * kDt, 1.0);
    const double choke = 1.0 + 0.8 * core_.stall() * std::sin(kTwoPi * stallCell_);
    const double coreBeam = dbToGain(3.0 - 8.0 * square((angle - 120.0) / 90.0));
    rumbleLevel_.to(coreLevel_ * coreBeam * (burning * swell * choke * (1.0 + std::max(1.2 * roughness_, 2.0 * core_.stall())) + 0.8 * reheat_));
    rumble_.setPeak(lerp(293.0, 130.0, std::max(rough, 0.6 * reheat_)));
    // A weak flame sets the tailpipe humming, a quarter of a wave long, and the
    // note climbs as the gas in it heats up.
    if (spec_.tailpipe > 0.0 && (roughness_ > 0.001 || pipeHeard_)) {
      const double sound = std::sqrt(1.35 * 287.0 * (273.0 + core_.temperature()));
      pipe_.updateAt(sound / (4.0 * spec_.tailpipe), coreLevel_ * coreBeam * 3.0 * burning * square(roughness_), startRng_);
      pipeHeard_ = roughness_ > 0.001;
    }
    thumpLevel_.to(coreLevel_ * thump_);
    thumpNoise_.set(48.0, 0.9);

    hissLevel_.to(spec_.inletHissDb > 0.0 ? hissGain * splToPa(spec_.inletHissDb) * std::pow(now_.high, 2.6) * inletBeam(angle) : 0.0);
    hiss_.set(std::clamp(5200.0 * now_.high, 300.0, 9000.0), 0.4);

    // Recorded GE90 starts are led by a tone at fan blade rate that swells as the
    // fan passes half its idle speed and has faded again by the time it settles.
    if (growl_) {
      const double spun = now_.low / spec_.line.front().low;
      const double window = startGate_ * smoothstep(0.20, 0.62, spun) * smoothstep(1.02, 0.70, spun);
      growl_->updateAt(spec_.fan->blades * lowHz, splToPa(spec_.startGrowlDb) * window * std::hypot(inletBeam(angle), 0.4), rng_);
    }

    // Fan blades sit loose in their slots. Once the fan is too slow to hold them
    // there, each drops from one side to the other twice a turn: a rattle that begins
    // with the loosest few and slows down to single clacks.
    if (bladesHang_ > 0.0 && lowHz > 0.0 && lowHz < hangs(1.0)) {
      const auto blades = 2 * loose_.size();
      const auto before = static_cast<std::size_t>(clackTurn_);
      clackTurn_ += static_cast<double>(blades) * lowHz * kBlock * kDt;
      if (const auto now = static_cast<std::size_t>(clackTurn_); now != before) {
        const double play = loose_[now % loose_.size()];
        const double hit = play * startRng_.range(0.6, 1.0) * std::max(0.0, 1.0 - square(lowHz / hangs(play)));
        clackNoise_.set(900.0 + 1400.0 * loose_[(3 * now) % loose_.size()], 1.2);
        clack_ = std::max(clack_, splToPa(92.0) * hit * std::hypot(inletBeam(angle), 0.4));
      }
      if (clackTurn_ >= static_cast<double>(blades)) clackTurn_ -= static_cast<double>(blades);
    }

    if (spec_.howl > 0.0) {
      const double n = now_.low;
      const double window = smoothstep(0.79, 0.825, n) * smoothstep(0.90, 0.86, n);
      const double hz = 5.4 * lowHz * (1.0 + 0.004 * howlDrift_.step(rng_));
      const double level = spec_.howl * splToPa(132.0) * window * std::exp(0.35 * howlDrift_.value()) * dbToGain(-6.0 * square((angle - 110.0) / 90.0));
      howl_.to(1, 0.0, level);
      howl_.to(2, 0.45 * level * std::sin(0.6), 0.45 * level * std::cos(0.6));
      howl_.to(3, 0.22 * level * std::sin(1.9), 0.22 * level * std::cos(1.9));
      howlStep_ = kTwoPi * hz * kDt;
    }

    if (propeller_) {
      const double omega = kTwoPi * shaftHz;
      PropellerState state;
      state.omega = omega;
      state.airspeed = aspect.airspeed;
      const double watts = spec_.shaftPower * now_.power * std::min(1.0, now_.shaft * now_.shaft * now_.shaft * 1.02);
      state.torque = omega > 1.0 ? watts / omega : 0.0;
      const double disc = kPi / 4.0 * square(spec_.propeller->diameter);
      const double staticThrust = std::cbrt(2.0 * kAirDensity * disc) * std::pow(0.68 * watts, 2.0 / 3.0);
      state.thrust = std::min(staticThrust, 0.85 * watts / std::max(1.0, aspect.airspeed));
      state.cosAxis = aspect.toListener.x;
      propeller_->update(state);
    }
  }

  // Whatever turns or whistles, for a whole block; tick() adds the noise.
  void addTones() {
    const auto turn = [](double& phase, double step) {
      Block angle;
      for (std::size_t n = 0; n < kBlock; ++n) angle[n] = phase + static_cast<double>(n + 1) * step;
      phase = std::fmod(phase + kBlock * step, kTwoPi);
      return angle;
    };
    inletTones_ = machineTones_ = exhaustTones_ = Block{};
    const Block lowAngle = turn(lowPhase_, lowStep_);
    shaftAngle_ = turn(shaftPhase_, shaftStep_);
    if (fan_) fan_->addTones(inletTones_, lowAngle);
    for (ToneLine& t : tones_) t.addTo(t.spec().facing == Facing::Forward ? inletTones_ : machineTones_);
    if (growl_) growl_->addTo(inletTones_);
    if (rowsHeard_)
      for (ToneLine& t : rows_) t.addTo(inletTones_);
    if (starterHeard())
      for (ToneLine& t : whines_) t.addTo(machineTones_);
    if (starterHeard() && spec_.auxiliaryDb > 0.0) auxiliary_.addTo(machineTones_);
    if (pipeHeard_) pipe_.addTo(exhaustTones_);
    if (spec_.howl > 0.0) {
      Block cosine, sine;
      cosSin(howlPhase_ + howlStep_, howlStep_, cosine, sine);
      howl_.addTo(exhaustTones_, cosine, sine);
      howlPhase_ = std::fmod(howlPhase_ + kBlock * howlStep_, kTwoPi);
    }
  }

  StemFrame tick(std::size_t n) {
    StemFrame out;
    double inlet = inletTones_[n] + hiss_.tick(rng_) * hissLevel_.tick();
    if (fan_) inlet += fan_->tick(rng_);
    if (clack_ > 1e-7) inlet += clackNoise_.tick(startRng_) * clack_, clack_ *= 0.994;
    double machinery = machineTones_[n];
    if (starterHeard()) machinery += starterSound();

    double jet = 0.0;
    for (JetNoise& j : jets_) jet += j.tick(rng_);
    if (spec_.underWing) jet += wing_.tick(startRng_) * wingLevel_.tick();

    out[Stem::Inlet] = inlet;
    out[Stem::Mechanical] = machinery;
    out[Stem::Jet] = jet;
    const double rumble = rumble_.tick(rng_) * rumbleLevel_.tick();
    out[Stem::Exhaust] = exhaustTones_[n] + rumble + thumpNoise_.tick(rng_) * thumpLevel_.tick();
    return out;
  }

  bool starterHeard() const { return phase_ == Phase::Starting || starterSpin_ > 0.0; }

  // Speed below which a blade with this much play drops: friction from 0.5 for the
  // snuggest down to 0.1 for the loosest (estimate).
  double hangs(double play) const { return bladesHang_ * lerp(0.8, 1.7, std::cbrt(play)); }

  // The starter's clutch lets go of the engine, and it runs down by itself.
  void updateStarter(double coreHz, double dt) {
    const bool engaged = core_.turning();
    starterSpin_ = engaged ? std::max(now_.high, 0.001) : starterSpin_ * std::exp(-dt / 2.5);
    if (!engaged && starterSpin_ < 0.005 && std::max(starterPull_, auxiliarySpool_) < 0.002) starterSpin_ = 0.0;  // silent
    starterPull_ += ((engaged ? 1.0 : 0.0) - starterPull_) * smoothingCoeff(engaged ? 0.35 : 0.15, dt);
    const double hz = now_.high > 0.0 ? coreHz * starterSpin_ / now_.high : 0.0;
    const double free = std::min(1.0, starterSpin_ / spec_.start.fuelOn);
    for (ToneLine& t : whines_) t.updateAt(t.spec().order * hz, splToPa(t.spec().db) * free * lerp(0.3, 1.0, starterPull_), startRng_);
    starterNoise_.to((spec_.starterAirDb > 0.0 ? splToPa(spec_.starterAirDb) : splToPa(spec_.starterToneDb) * free) * starterPull_);
    // A small gas turbine that does the turning whines at a speed of its own.
    if (spec_.auxiliaryDb > 0.0) {
      auxiliarySpool_ += ((engaged ? 1.0 : 0.0) - auxiliarySpool_) * smoothingCoeff(1.6, dt);
      const double level = splToPa(spec_.auxiliaryDb) * auxiliarySpool_;
      auxiliary_.updateAt(5200.0 * auxiliarySpool_, 0.35 * level, startRng_);
      auxiliaryLevel_.to(level);
    }
  }

  double starterSound() {
    double sound = 0.0;
    const bool engaged = core_.turning();
    sound += starterNoise_.tick() * (starterHiss_.tick(startRng_) + 0.4 * starterRush_.tick(startRng_));
    if (spec_.auxiliaryDb > 0.0) sound += 2.0 * auxiliaryLevel_.tick() * auxiliaryHiss_.low(rng_.white());
    // Igniters come on with the fuel: a dry snap about once a second.
    if (engaged && fuel_) {
      if ((snapTimer_ -= kDt) <= 0.0) snapTimer_ = rng_.range(0.75, 0.85), snap_ = 1.0;
    }
    snap_ = flushed(0.992 * snap_);
    return sound + splToPa(100.0) * snap_ * rng_.white();
  }

  TurbineSpec spec_;
  Rng rng_, startRng_;  // the second for the wing and most of what is only heard in a start, so that these leave the rest alone
  CoreStart core_;
  std::optional<FanNoise> fan_;
  std::vector<ToneLine> tones_;
  std::vector<ToneLine> rows_, whines_;  // heard in a start only: rear compressor rows, starter
  std::optional<ToneLine> growl_;
  ToneLine pipe_{ToneSpec{}, startRng_}, auxiliary_{ToneSpec{}, startRng_};
  std::vector<JetNoise> jets_;
  std::vector<double> loose_;  // how much play each fan blade has, 0..1
  std::optional<Propeller> propeller_;

  Phase phase_ = Phase::Off;
  bool starter_ = false, fuel_ = false, automatic_ = false;
  bool early_ = false;  // the fuel last went on before the core was fast enough
  double dwell_ = 0.0, coughTimer_ = 0.0, progress_ = 0.0;
  OperatingPoint now_{0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
  OperatingPoint leftover_ = now_;  // how far the spools still are from idle when the core gets there
  bool reheatWanted_ = false, parked_ = true, settled_ = false;
  double startGate_ = 0.0, auxiliarySpool_ = 0.0;
  double reheat_ = 0.0, thump_ = 0.0, roughness_ = 0.0, catching_ = 0.0;
  double speedTrim_ = 1.0;

  Drift rumbleSwell_, howlDrift_, hunt_;
  SimilarityNoise rumble_{SimilarityNoise::Shape::LargeScale}, wing_{SimilarityNoise::Shape::LargeScale};
  BandNoise thumpNoise_, hiss_, starterHiss_, starterRush_, clackNoise_;
  double coreLevel_ = 0.0;
  bool rowsHeard_ = false, pipeHeard_ = false;
  double bladesHang_ = 0.0, clackTurn_ = 0.0, clack_ = 0.0, stallCell_ = 0.0;
  Ramp starterNoise_, auxiliaryLevel_, wingLevel_, rumbleLevel_, thumpLevel_, hissLevel_;
  Overtones howl_{3};
  Block shaftAngle_{}, inletTones_{}, machineTones_{}, exhaustTones_{};  // across the current block
  double lowPhase_ = 0, lowStep_ = 0, shaftPhase_ = 0, shaftStep_ = 0, howlPhase_ = 0, howlStep_ = 0;
  double starterSpin_ = 0, starterPull_ = 0, snapTimer_ = 0.3, snap_ = 0;
  OnePole auxiliaryHiss_{2500.0};
};

}  // namespace

double corePowerLevelDb(const CoreCycle& c) {
  constexpr double kAmbientTemperature = 288.15, kAmbientSoundSpeed = 340.294;
  const double constant = std::pow(10.0, (c.large ? -60.53 : -64.53) / 10.0);
  const double heating = (c.exitTemperature - c.inletTemperature) / c.inletTemperature;
  const double watts = constant * c.airflow * square(kAmbientSoundSpeed) * square(heating) * square(c.pressureRatio) *
                       std::pow(c.turbineDrop / kAmbientTemperature, -4.0);
  return 10.0 * std::log10(watts / 1e-12);
}

const char* coreDial(const TurbineSpec& s) {
  if (s.fixedShaft || s.highRpm <= 0.0) return "RPM";
  if (!s.fan) return s.propeller ? "NG" : "N1";
  return s.midRpm > 0.0 ? "N3" : "N2";
}

std::unique_ptr<ShaftEngine> makeTurbineEngine(const TurbineSpec& spec, std::uint64_t seed) {
  return std::make_unique<TurbineEngine>(spec, seed);
}

}  // namespace aero
