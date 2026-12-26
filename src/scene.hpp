// Puts engines on an aircraft, the aircraft in the air, and a listener nearby.
#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "atmosphere.hpp"
#include "catalog.hpp"
#include "jet_noise.hpp"
#include "wav.hpp"

namespace aero {

enum class View { Ramp, Flyby, Cockpit };
const char* viewName(View view);
std::optional<View> parseView(const std::string& name);

struct SceneOptions {
  View view = View::Ramp;
  double distance = 0.0;  // m; ramp distance or fly-by height, 0 = aircraft default
  double bearing = -1.0;  // degrees off the nose for the ramp view, < 0 = default
  double speed = 0.0;     // m/s for the fly-by, 0 = default
  std::uint64_t seed = 1;
  bool stillAir = false;  // no eddies between aircraft and listener, for measuring
};

class Scene {
 public:
  Scene(const Aircraft& aircraft, const SceneOptions& options);

  void start();  // the crew starts every engine that is not running, one after another
  void startOne(std::size_t engine);  // just this one, now
  void stop();
  // One engine by hand, 0-based. A pending start by the crew is called off.
  void setStarter(std::size_t engine, bool on);
  void setFuel(std::size_t engine, bool on);
  // Takes over the engines, levers and all, of a scene with the same aircraft,
  // so that walking to another spot does not restart them.
  void adopt(Scene& other);
  void settle(double throttle, double at = 0.0);  // `at`: seconds into the scene
  void setThrottle(double throttle);
  void setSpecial(bool on);
  void setStemGain(Stem stem, double gain);

  // Sound pressure in pascals at the listener's two ears.
  void render(std::span<StereoFrame> out);

  std::size_t engineCount() const { return units_.size(); }
  Telemetry telemetry(std::size_t engine = 0) const;
  double distance() const;  // m, aircraft to listener right now
  double passSeconds() const { return passSeconds_; }
  double overheadSeconds() const;  // when the sound of the closest approach arrives
  const Aircraft& aircraft() const { return aircraft_; }

 private:
  using Gains = std::array<double, kStemCount>;
  struct Path {  // one acoustic ray: engine to ear, direct or off the ground
    Vec3 ear;
    double delay = 0.0;  // samples
    double gain = 0.0;   // by distance and, for the ear below ground, by what the ground gives back
    double wander = 0.0;  // samples, from warm and cool eddies on the way
  };
  // What the ground returns of a source metres tall: an echo from its top, one
  // from its bottom and two in between, each over a path of its own length. In
  // the bass they agree and the reflection is a mirror image. Where they do not,
  // the energy missing from their sum is in their differences. That rest goes
  // through three short all-passes, which keep its spectrum and lose its phase, so
  // that it adds up with the direct sound and does not carve notches into it.
  struct Bounce {
    DelayLine recent{1000};
    OnePole treble{500.0};  // below it the all-passes hardly turn the phase, and the rest would cut notches
    std::array<DelayLine, 3> scatter{DelayLine(89), DelayLine(107), DelayLine(139)};
    Block process(const Block& x, double spread);  // comes out `spread` samples late
  };
  struct Unit {
    std::unique_ptr<Engine> engine;
    Vec3 mount;
    double startAt = -1.0;  // seconds, < 0 when no start is pending
    double trim = 1.0;      // no two throttle levers line up exactly
    Gains flight{1, 1, 1, 1, 1};  // what moving does to each stem, last block
    DelayLine air;
    AirFilter absorption[2];
    OnePole ground[2];
    Bounce bounce[2];
    // Air is not quite linear: the loudest jets steepen into shocks on their way.
    ShockFormer shocks[2];
    double directPower = 0.0, totalPower = 0.0;  // at the left ear, referred to 1 m
    OnePole shadow[2];
    std::array<Path, 4> paths;  // left, right, left image, right image
    Drift scintillation[4];     // three bands, and the slow swell they share
    Drift shimmer;              // of the ground path against the direct one
    OnePole splitLow[2], splitHigh[2];
    Ramp turbulence[3];
    // Cockpit view only
    Shelf skin[2][2];
    OnePole leak[2];
    std::array<StemFrame, kBlock> stems;
  };

  Vec3 aircraftPosition(double t) const;
  double heading(double t) const;  // +1 flying towards +x, -1 the other way
  double passFade(double t) const;
  double airspeed() const;
  void renderBlock(std::span<StereoFrame> out);
  void renderOutside(Unit& unit, std::span<StereoFrame> out);
  void renderCockpit(Unit& unit, std::span<StereoFrame> out);
  void updatePaths(Unit& unit, double t, bool jump);
  void emit(Unit& unit, std::size_t frames);
  void fillAir(double at);

  Aircraft aircraft_;
  SceneOptions options_;
  Rng rng_;
  std::vector<Unit> units_;
  Gains stemGain_{1, 1, 1, 1, 1};                  // wanted
  Gains gainFrom_ = stemGain_, gainTo_ = stemGain_;  // across the current block
  bool rendered_ = false;
  double throttle_ = 0.0;
  double time_ = 0.0;
  double halfSpan_ = 0.0;     // m, fly-by distance either side of the listener
  double longestAir_ = 0.0;   // s, the longest any sound is in flight
  double passSeconds_ = 0.0;  // duration of one pass
  std::array<Vec3, 2> ears_;
  std::array<StereoFrame, kBlock> carry_{};
  std::size_t carried_ = 0;

  // Small-cabin reverberation
  std::array<DelayLine, 4> room_{DelayLine(1024), DelayLine(1024), DelayLine(1024), DelayLine(1024)};
  std::array<OnePole, 4> roomDamping_{OnePole(1800), OnePole(1700), OnePole(1500), OnePole(1400)};
  OnePole betweenEars_{500.0};
};

// The ear barely registers the deepest components, so neither does the level ride.
class Loudness {
 public:
  double process(double x) { return second_.high(first_.high(x)); }

 private:
  OnePole first_{200.0}, second_{200.0};
};

// Turns pascals into something a loudspeaker can play. Aircraft span more than
// 60 dB between idle and take-off, so the level rides gently towards a target,
// as a camera operator's hand would, and a look-ahead limiter guards the top.
class Output {
 public:
  static constexpr double kRatio = 1.8;      // 1 = natural dynamics
  static constexpr double kPassRatio = 1.4;  // coming and going is what a fly-by is about
  static double ratioFor(View view) { return view == View::Flyby ? kPassRatio : kRatio; }

  explicit Output(double referencePa, double ratio = kRatio) : referenceDb_(gainToDb(std::max(referencePa, 1e-5))), ratio_(ratio) {}
  void process(std::span<StereoFrame> frames);

 private:
  static constexpr double kTargetDb = -20.0;  // full scale, at the reference level
  static constexpr int kLookahead = 96;

  double referenceDb_, ratio_;
  Loudness weightingL_, weightingR_;
  double level_ = 0.0, levelDb_ = 0.0;
  double ride_ = 0.0, rideTarget_ = 0.0;
  double limiter_ = 1.0;
  bool primed_ = false;
  std::array<StereoFrame, kLookahead> delay_{};
  std::array<double, kLookahead> peaks_{};
  double peak_ = 0.0;  // the highest of them
  std::size_t head_ = 0;
};

// Loudness-weighted RMS pressure this aircraft reaches at the listener at full
// power (going over, for a fly-by), found by listening to one engine for a moment.
// With reheat fitted, halfway between the levels without it and with it.
double referenceLevel(const Aircraft& aircraft, const SceneOptions& options);

// The same for the loudest stretch of so many seconds in a recording.
double loudestMoment(std::span<const StereoFrame> audio, double seconds);

}  // namespace aero
