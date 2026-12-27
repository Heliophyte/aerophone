// The contract between an engine model and the rest of the program.
#pragma once

#include <array>
#include <cmath>
#include <span>
#include <string>

#include "dsp.hpp"

namespace aero {

struct Vec3 {
  double x = 0, y = 0, z = 0;
  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
  double length() const { return std::sqrt(x * x + y * y + z * z); }
};

// The distinct places sound leaves an aircraft engine. Models keep them apart
// so they can be soloed, and so the cockpit view can treat them differently.
enum class Stem : int { Propeller, Exhaust, Inlet, Jet, Mechanical };
inline constexpr int kStemCount = 5;
inline constexpr std::array<const char*, kStemCount> kStemNames = {"propeller", "exhaust", "inlet", "jet", "mechanical"};

// Sound pressure in pascals, free field, referred to 1 m from the engine in the
// direction of the listener. Directivity is already applied.
struct StemFrame {
  std::array<double, kStemCount> pa{};
  double& operator[](Stem s) { return pa[static_cast<std::size_t>(s)]; }
  double operator[](Stem s) const { return pa[static_cast<std::size_t>(s)]; }
};

// Where the listener is, seen from the engine at the moment of emission.
// Body axes: x forward, y left, z up. `toListener` has unit length.
struct Aspect {
  Vec3 toListener{0.0, 1.0, 0.0};
  double airspeed = 0.0;  // m/s
};

enum class Phase { Off, Starting, Running, Stopping };

struct Gauge {
  const char* label = "";
  const char* unit = "";
  double value = 0.0;
  double fraction = 0.0;  // of full scale, for drawing a bar
  double mark = 0.0;      // where the dial has a line, as a fraction: fuel goes in here, or a limit; 0 = none
};

// How a start is going, for whoever is at the controls.
enum class Advice {
  None,       // nothing to say
  Rest,       // stands still, everything off
  Wait,       // the starter turns it, too slowly for fuel yet
  FuelNow,    // the moment for the fuel
  StarterNow, // the moment for the starter
  Lighting,   // fuel on, waiting for a flame
  NoLight,    // it should have lit by now
  Climbing,   // burning and speeding up
  Hot,        // too hot: a real engine is being damaged
  Coasting,   // too hot, and still too fast for the starter to go back in
  StarterOut, // burning, but the starter let go before it could carry itself
  Hung,       // burning, but no longer speeding up
  Purge,      // fuel off again; the starter blows out heat and unburnt fuel
  Flooded,    // more fuel than air: nothing will fire
  Starved,    // the prime is burnt, and no fuel follows
  KickedBack, // it fired before the pistons were fast enough, and threw the starter out
  NoStarter,  // fuel on, but nothing turns the engine
  NoSparks,   // the pilot is holding the ignition off
  Idle,       // runs by itself
};

struct Telemetry {
  Phase phase = Phase::Off;
  std::array<Gauge, 6> gauges{};
  int gaugeCount = 0;
  bool starter = false, fuel = false;  // the two controls, as they stand
  bool automatic = false;              // the crew is working them
  bool early = false;                  // the fuel went on too soon, and that is what is wrong
  Advice advice = Advice::None;
  void add(const Gauge& g) {
    if (gaugeCount < static_cast<int>(gauges.size())) gauges[static_cast<std::size_t>(gaugeCount++)] = g;
  }
};

class Engine {
 public:
  virtual ~Engine() = default;

  // A practised crew works both controls below at the right moments.
  virtual void start() = 0;
  virtual void stop() = 0;  // cut fuel and let it run down

  // Or by hand. What "fuel" is depends on the engine: a fuel lever, a mixture
  // lever, a primer. Either call takes the engine away from the crew.
  virtual void setStarter(bool on) = 0;
  virtual void setFuel(bool on) = 0;

  // Jump straight to steady running at this lever position and airspeed, m/s.
  virtual void settle(double throttle, double airspeed = 0.0) = 0;

  // Lever position, 0 = idle, 1 = maximum.
  void setThrottle(double t) { throttle_ = clamp01(t); }
  double throttle() const { return throttle_; }

  // Type-specific extra control: afterburner, blip switch, ...
  virtual void setSpecial(bool) {}

  // Loud enough for its waves to steepen into shocks on the way to the listener.
  virtual bool crackles() const { return false; }

  // Renders one block, kBlock samples.
  virtual void process(std::span<StemFrame> out, const Aspect& aspect) = 0;
  virtual Telemetry telemetry() const = 0;

 protected:
  double throttle_ = 0.0;
};

// An engine whose output shaft drives something outside the model, such as a
// helicopter transmission.
class ShaftEngine : public Engine {
 public:
  virtual double shaftSpeed() const = 0;     // fraction of rated speed
  virtual double shaftPower() const = 0;     // fraction of maximum power
};

}  // namespace aero
