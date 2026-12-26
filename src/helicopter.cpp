#include "helicopter.hpp"

namespace aero {
namespace {

class Helicopter final : public Engine {
 public:
  Helicopter(const HelicopterSpec& spec, std::uint64_t seed)
      : spec_(spec), rng_(seed + 99), turbine_(makeTurbineEngine(spec.turbine, seed)), main_(spec.mainRotor, seed * 3 + 1), tail_(spec.tailRotor, seed * 5 + 2), slapMood_(0.35, rng_), gearDrift_(4.0, rng_) {}

  void start() override { turbine_->start(); }
  void stop() override { turbine_->stop(); }
  void setStarter(bool on) override { turbine_->setStarter(on); }
  void setFuel(bool on) override { turbine_->setFuel(on); }
  void settle(double throttle, double airspeed) override {
    setThrottle(throttle);
    turbine_->settle(throttle, airspeed);
    speed_ = turbine_->shaftSpeed();
    collective_ = throttle;
  }

  void process(std::span<StemFrame> out, const Aspect& aspect) override {
    const double dt = static_cast<double>(out.size()) * kDt;
    turbine_->setThrottle(throttle_);
    turbine_->process(out, aspect);
    if (turbine_->telemetry().phase == Phase::Off) {
      speed_ = 0.0;
      return;
    }

    // Seven metres of blade do not change speed in a hurry.
    speed_ += (turbine_->shaftSpeed() - speed_) * smoothingCoeff(1.6, dt);
    collective_ += (throttle_ - collective_) * smoothingCoeff(0.7, dt);
    updateRotors(aspect);

    Block main, tail, gear, passing, slap, cosine, sine;
    for (std::size_t n = 0; n < kBlock; ++n) {
      const double before = mainAngle_;
      mainAngle_ += mainStep_;
      launchPulses(before, mainAngle_);
      if (mainAngle_ > kTwoPi) mainAngle_ -= kTwoPi;
      tailAngle_ += mainStep_ * spec_.tailGearRatio;
      if (tailAngle_ > kTwoPi) tailAngle_ -= kTwoPi;
      gearAngle_ += mainStep_ * spec_.gearboxOrder;
      if (gearAngle_ > kTwoPi) gearAngle_ -= kTwoPi;
      main[n] = mainAngle_, tail[n] = tailAngle_, gear[n] = gearAngle_;
      passing[n] = spec_.mainRotor.blades * mainAngle_ + 2.0;
      slap[n] = pulses();
    }
    const Block thump = main_.render(main), buzz = tail_.render(tail);
    cosSin(passing, cosine, sine);
    Block whine{};
    for (std::size_t n = 0; n < out.size(); ++n) out[n][Stem::Propeller] += thump[n] + buzz[n] * (1.0 + 0.35 * cosine[n]) + slap[n];
    cosSin(gear, cosine, sine);
    gears_.addTo(whine, cosine, sine);
    for (std::size_t n = 0; n < out.size(); ++n) out[n][Stem::Mechanical] += whine[n];
  }

  Telemetry telemetry() const override {
    Telemetry t = turbine_->telemetry();
    for (int i = 0; i < t.gaugeCount; ++i)
      if (std::string(t.gauges[static_cast<std::size_t>(i)].label) == "PROP") {
        t.gauges[static_cast<std::size_t>(i)] = {"ROTOR", "rpm", speed_ * spec_.turbine.shaftRpm, speed_ / 1.05};
      }
    return t;
  }

 private:
  struct Pulse {
    double age = 1.0;    // s, negative while waiting to be heard
    double width = 1e-3;  // s
    double level = 0.0;  // Pa at 1 m
    bool thickness = false;
  };

  void updateRotors(const Aspect& aspect) {
    const double omega = kTwoPi * speed_ * spec_.turbine.shaftRpm / 60.0;
    mainStep_ = omega * kDt;
    const double load = square(speed_) * lerp(0.12, 1.0, collective_);

    PropellerState state;
    state.omega = omega;
    state.airspeed = 0.4 * aspect.airspeed;
    state.thrust = spec_.liftNewtons * load;
    state.torque = omega > 0.5 ? spec_.rotorPower * lerp(0.15, 1.0, collective_) * std::pow(speed_, 3.0) / omega : 0.0;
    state.cosAxis = aspect.toListener.z;
    main_.update(state);

    state.omega = omega * spec_.tailGearRatio;
    state.thrust = 0.07 * spec_.liftNewtons * load;
    state.torque = omega > 0.5 ? 0.09 * spec_.rotorPower * lerp(0.2, 1.0, collective_) * std::pow(speed_, 3.0) / state.omega : 0.0;
    state.cosAxis = aspect.toListener.y;
    tail_.update(state);

    // Slap comes and goes as the rotor drifts in and out of its own wake. It
    // needs collective, and forward speed makes it bite; it beams down and ahead.
    const double tip = 0.5 * spec_.mainRotor.diameter * omega;
    const double moving = smoothstep(5.0, 30.0, aspect.airspeed);
    const double mood = std::exp(0.45 * slapMood_.step(rng_));
    const double ahead = 0.55 + 0.45 * aspect.toListener.x;
    slap_ = 2e-5 * dbToGain(spec_.slapDb) * std::pow(tip / 248.0, 5.0) * lerp(0.10, 1.0, smoothstep(0.15, 0.8, collective_)) * lerp(0.30, 1.0, moving) * mood * ahead;

    const double advancing = (tip + aspect.airspeed) / kSoundSpeed;
    impulsive_ = 2e-5 * dbToGain(spec_.slapDb + 3.0) * smoothstep(0.80, 0.93, advancing) * std::max(0.0, aspect.toListener.x) * (1.0 - std::abs(aspect.toListener.z));
    pulseWidth_ = 0.22 * spec_.mainRotor.chord / std::max(20.0, tip);

    const double gear = 2e-5 * dbToGain(spec_.gearboxDb) * std::pow(speed_, 2.0) * (1.0 + 0.3 * gearDrift_.step(rng_));
    gears_.to(1, 0.0, gear);
    gears_.to(3, 0.6 * gear * std::sin(0.4), 0.6 * gear * std::cos(0.4));
    gears_.to(5, 0.35 * gear * std::sin(1.3), 0.35 * gear * std::cos(1.3));
  }

  void launchPulses(double from, double to) {
    const int blades = spec_.mainRotor.blades;
    for (int b = 0; b < blades; ++b) {
      const double mark = kTwoPi * (b + 0.35) / blades;
      if (!(from < mark && to >= mark)) continue;
      const double character = b == 0 ? 1.0 : 0.82;  // one blade always tracks a little high
      // Two or three vortices are crossed in quick succession.
      const int crossings = 2 + (rng_.chance(0.45) ? 1 : 0);
      double wait = 0.0;
      for (int i = 0; i < crossings; ++i) {
        const double level = slap_ * character * std::exp(0.28 * rng_.gauss()) * (i == 0 ? 1.0 : 0.55);
        launch({-wait, pulseWidth_ * rng_.range(0.85, 1.3) * (1.0 + 0.5 * i), level, false});
        wait += rng_.range(0.004, 0.010);
      }
      if (impulsive_ > 0.0) launch({-0.012, 2.2 * pulseWidth_, impulsive_, true});
    }
  }

  void launch(const Pulse& p) {
    pulses_[nextPulse_] = p;
    pulses_[nextPulse_].age -= 5.0 * p.width;  // let the leading skirt sound first
    nextPulse_ = (nextPulse_ + 1) % pulses_.size();
  }

  double pulses() {
    double sum = 0.0;
    for (Pulse& p : pulses_) {
      if (p.level == 0.0) continue;
      p.age += kDt;
      const double x = p.age / p.width;
      if (x < -5.0) continue;
      if (x > 5.0) {
        p.level = 0.0;
        continue;
      }
      const double bell = std::exp(-0.5 * x * x);
      // Vortex cut: a sharp doublet. Transonic tip: a deep rarefaction.
      sum += p.level * (p.thickness ? -(1.0 - 0.35 * x * x) * bell : -1.65 * x * bell);
    }
    return sum;
  }

  HelicopterSpec spec_;
  Rng rng_;
  std::unique_ptr<ShaftEngine> turbine_;
  Propeller main_, tail_;
  Drift slapMood_, gearDrift_;
  double speed_ = 0.0, collective_ = 0.0;
  double mainAngle_ = 0.0, mainStep_ = 0.0, tailAngle_ = 0.0, gearAngle_ = 0.0;
  double slap_ = 0.0, impulsive_ = 0.0, pulseWidth_ = 1e-3;
  Overtones gears_{5};
  std::array<Pulse, 16> pulses_{};
  std::size_t nextPulse_ = 0;
};

}  // namespace

std::unique_ptr<Engine> makeHelicopter(const HelicopterSpec& spec, std::uint64_t seed) {
  return std::make_unique<Helicopter>(spec, seed);
}

}  // namespace aero
