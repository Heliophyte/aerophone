#include "core_start.hpp"

namespace aero {
namespace {

constexpr double kAmbient = 15.0;   // C
constexpr double kPuddling = 0.12;  // share of the unlit fuel that stays aboard on a good start

}  // namespace

CoreStart::CoreStart(const StartSpec& spec, double idleSpeed, double coastSeconds, double kindling)
    : spec_(spec), idleSpeed_(idleSpeed), coast_(coastSeconds), kindlingRate_(kindling / spec.lightSeconds) {
  // The starter's torque falls in a straight line to nothing at cut-out, and the
  // drag grows with speed, so the core nears its motoring speed exponentially.
  const double tau = spec_.fuelOnSeconds / std::log(spec_.motoring / (spec_.motoring - spec_.fuelOn));
  cranking_ = tau / (1.0 - spec_.motoring / spec_.cutout);
  starterStall_ = spec_.motoring / cranking_ / (1.0 - spec_.motoring / spec_.cutout);
  minimumFlow_ = spec_.fuelOn * usualRise(spec_.fuelOn);

  // Scale the climb so that a good start takes as long as its crews report.
  double seconds = 0.0;
  for (int i = 0; i < 400; ++i) {
    const double step = (idleSpeed_ - spec_.fuelOn) / 400.0;
    seconds += step / usualGain(spec_.fuelOn + (i + 0.5) * step);
  }
  gain_ = seconds / std::max(1.0, spec_.idleSeconds - spec_.lightSeconds);
}

// Climbs to a peak part of the way up, then sinks to the idle value.
double CoreStart::usualRise(double speed) const {
  const double x = clamp01((speed - spec_.fuelOn) / (idleSpeed_ - spec_.fuelOn));
  const double peak = spec_.peak - kAmbient, idle = spec_.idle - kAmbient;
  return x < 0.45 ? peak * lerp(0.75, 1.0, smoothstep(0.0, 0.45, x)) : lerp(peak, idle, smoothstep(0.45, 1.0, x));
}

// Hesitant just after light-off, brisk in the middle, easing into idle.
double CoreStart::usualGain(double speed) const {
  const double x = clamp01((speed - spec_.fuelOn) / (idleSpeed_ - spec_.fuelOn));
  return gain_ * idleSpeed_ * lerp(0.6, 1.25, smoothstep(0.0, 0.6, x)) * std::min(1.0, (1.0 - x) / 0.12 + 0.08);
}

// Until the core sustains itself, a good part of the climb is the starter's work.
double CoreStart::starterHelp(double speed) const {
  if (speed >= spec_.cutout) return 0.0;
  const double push = starterStall_ * (1.0 - speed / spec_.cutout);
  const double sustaining = lerp(spec_.fuelOn, spec_.cutout, kSustaining);
  return lit_ ? std::max(push, bite(speed) * usualGain(speed) * (spec_.cutout - speed) / (spec_.cutout - sustaining)) : push;
}

void CoreStart::step(double dt, bool starter, bool fuel) {
  engaged_ = starter && speed_ < spec_.cutout;

  // Fuel. The pump hangs on the engine's own gearbox: no turning, no flow.
  const double pumped = smoothstep(0.02, 0.4 * spec_.fuelOn, speed_);
  const double flow = fuel ? std::max(spec_.fuelOn, speed_) * usualRise(speed_) * pumped : 0.0;
  if (!fuel) lit_ = false, kindling_ = waiting_ = 0.0;
  if (fuel && !lit_) {
    if (waiting_ == 0.0) hottest_ = 0.0;
    waiting_ += dt;
    // Without a breeze to carry it off, most of the spray falls to the floor.
    puddle_ += lerp(0.6, kPuddling, smoothstep(0.2, 1.0, speed_ / spec_.fuelOn)) * flow * dt;
    // In slow air the spray takes longer to catch, and below a crawl it never does.
    kindling_ += dt * kindlingRate_ * smoothstep(0.05 * spec_.fuelOn, 0.35 * spec_.fuelOn, speed_);
    if (kindling_ >= 1.0) {
      lit_ = true;
      waiting_ = 0.0;
      bang_ = std::clamp(puddle_ / (kPuddling * minimumFlow_ * spec_.lightSeconds), 0.5, 6.0);
    }
  }
  if (lit_ && speed_ < 0.25 * spec_.fuelOn) lit_ = false, kindling_ = 0.0;
  const double flare = lit_ ? puddle_ / 1.2 : 0.0;
  puddle_ = std::max(0.0, puddle_ - (flare + 0.1 * puddle_ * speed_ / spec_.fuelOn) * dt);
  flame_ += ((lit_ ? 1.0 : 0.0) - flame_) * smoothingCoeff(lit_ ? 0.3 : 0.12, dt);

  // Heat. What the last run left in the metal warms the air of the next one.
  // Below the proper speed the airflow falls away faster than the speed does.
  const double air = std::max(0.02, speed_ * std::min(1.0, square(speed_ / spec_.fuelOn)) * (1.0 - 0.5 * stall_));
  const double burning = std::min(1200.0, flame_ * (flow + flare) / air);
  rise_ += (burning - rise_) * smoothingCoeff(0.7, dt);
  const double soak = rise_ > metal_ ? 12.0 : 25.0 / std::max(0.05, speed_ / spec_.fuelOn);
  metal_ += (0.8 * rise_ - metal_) * smoothingCoeff(soak, dt);
  const double gas = kAmbient + std::max(rise_, metal_);  // no air leaves cooler than what it passes
  probe_ += (gas - probe_) * smoothingCoeff(0.9, dt);
  if (fuel) hottest_ = std::max(hottest_, probe_);

  // Too much heat chokes the compressor, and so does dawdling at one speed. A
  // stalled compressor stays stalled until it is allowed to cool.
  const double heat = rise_ / (spec_.limit - kAmbient);
  double trouble = std::max(smoothstep(1.0, 1.35, heat), 0.6 * smoothstep(2.0, 12.0, hangs_));
  if (heat > 0.6 && stall_ > 0.3) trouble = std::max(trouble, stall_);
  stall_ += (trouble - stall_) * smoothingCoeff(0.5, dt);

  // Torque, all of it per unit of inertia. The turbine is what a good start
  // needs besides the starter, less whatever the flame or the compressor lacks.
  const double drag = speed_ / (engaged_ || lit_ ? cranking_ : coast_);
  const double help = starterHelp(speed_);
  double push = engaged_ ? help : 0.0;
  if (lit_) {
    const double wanted = std::max(0.0, drag + usualGain(speed_) - help);
    push += wanted * std::min(1.1, rise_ / usualRise(speed_)) * bite(speed_) * (1.0 - 0.9 * stall_);
  }
  if (!lit_ && !engaged_) push -= 0.0015;  // bearings win in the end
  const double gain = push - drag;
  // Relit while it still runs down from power, it is above idle already.
  speed_ = std::clamp(speed_ + gain * dt, 0.0, lit_ ? std::max(idleSpeed_, speed_) : 1.2);
  hangs_ = lit_ && speed_ < idleSpeed_ && gain < 0.2 * usualGain(speed_) ? hangs_ + dt : 0.0;
}

void CoreStart::runAt(double speed, double temperature, double dt) {
  engaged_ = false;
  speed_ = speed;
  lit_ = true;
  flame_ += (1.0 - flame_) * smoothingCoeff(0.3, dt);
  stall_ *= std::exp(-dt / 0.5);
  hangs_ = waiting_ = 0.0;
  rise_ += (temperature - kAmbient - rise_) * smoothingCoeff(0.7, dt);
  metal_ += (0.8 * rise_ - metal_) * smoothingCoeff(30.0, dt);
  probe_ += (kAmbient + rise_ - probe_) * smoothingCoeff(0.9, dt);
}

void CoreStart::settle(double speed, double temperature) {
  speed_ = speed;
  rise_ = temperature - kAmbient;
  metal_ = 0.8 * rise_;
  probe_ = temperature;
  flame_ = kindling_ = 1.0;
  puddle_ = stall_ = bang_ = hangs_ = waiting_ = 0.0;
  lit_ = true;
}

double CoreStart::takeBang() {
  const double bang = bang_;
  bang_ = 0.0;
  return bang;
}

}  // namespace aero
