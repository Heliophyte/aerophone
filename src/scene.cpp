#include "scene.hpp"

#include <utility>

namespace aero {
namespace {

constexpr double kEarHeight = 1.6;
constexpr double kEarSpacing = 0.2;
constexpr double kGroundReflection = 0.85;
constexpr double kGroundTreble = 9000.0;  // Hz, where tarmac begins to swallow

// Who watches a fly-by stands on grass. Of what falls straight down it gives back as
// much as tarmac, but only half of what grazes it: plane-wave reflection off an
// admittance of .08 - .09 i, turf at some 500 Hz after Delany and Bazley. Its size
// only, not its phase, and one figure for all notes, though deep ones lose less.
// `slope`: sine of the angle.
double turfReflection(double slope) { return std::hypot(slope - 0.08, 0.09) / std::hypot(slope + 0.08, 0.09); }

// Turbulence near the ground on an ordinary day (Daigle, Piercy & Embleton):
// variance of the refractive index, and size of the eddies.
constexpr double kIndexVariance = 4e-6;
constexpr double kEddy = 1.1;  // m

// RMS wander of the acoustic path length over a distance, in metres.
double pathWander(double metres) { return std::sqrt(0.5 * std::sqrt(kPi) * kIndexVariance * metres * kEddy); }

}  // namespace

const char* viewName(View view) {
  switch (view) {
    case View::Ramp: return "ramp";
    case View::Flyby: return "flyby";
    case View::Cockpit: return "cockpit";
  }
  return "";
}

std::optional<View> parseView(const std::string& name) {
  for (View v : {View::Ramp, View::Flyby, View::Cockpit})
    if (name == viewName(v)) return v;
  return std::nullopt;
}

Scene::Scene(const Aircraft& aircraft, const SceneOptions& options) : aircraft_(aircraft), options_(options), rng_(options.seed * 977 + 5) {
  if (options_.distance <= 0.0) options_.distance = options_.view == View::Flyby ? aircraft_.flybyHeight : aircraft_.rampDistance;
  if (options_.bearing < 0.0) options_.bearing = aircraft_.rampBearing;
  if (options_.speed <= 0.0) options_.speed = aircraft_.flybySpeed;

  double reach = options_.distance + 40.0;
  if (options_.view == View::Flyby) {
    // The aircraft tracks along x while the listener faces +y, towards it.
    halfSpan_ = std::max(13.0 * options_.speed, 7.0 * options_.distance);
    passSeconds_ = 2.0 * halfSpan_ / options_.speed;
    ears_ = {Vec3{-kEarSpacing / 2, 0, kEarHeight}, Vec3{kEarSpacing / 2, 0, kEarHeight}};
    reach = std::hypot(halfSpan_, options_.distance + aircraft_.flybyOffset) + 60.0;
  } else {
    const double b = options_.bearing * kPi / 180.0;
    const Vec3 at{options_.distance * std::cos(b), options_.distance * std::sin(b), kEarHeight};
    // Facing the aircraft: the left ear sits a quarter turn counter-clockwise
    // from the line of sight.
    const Vec3 left{std::sin(b), -std::cos(b), 0.0};
    ears_ = {at + left * (kEarSpacing / 2), at + left * (-kEarSpacing / 2)};
  }

  // A fast aircraft was much further out when it made the sound now arriving.
  const double chase = options_.view == View::Flyby ? 1.0 - std::min(0.8, options_.speed / kSoundSpeed) : 1.0;
  longestAir_ = options_.view == View::Cockpit ? 0.01 : 1.1 * reach / (chase * kSoundSpeed);
  // Eddies drift through the line of sight, slowly on the wind, quickly when the
  // aircraft sweeps it along. This rate is for the ground path. Slowed down for an
  // aircraft still coming, as the fades are, it left lines sharper than recorded.
  const double churn = (4.0 + 0.5 * airspeed()) / (kPi * kEddy);
  for (std::size_t i = 0; i < aircraft_.mounts.size(); ++i) {
    Unit u{.engine = aircraft_.makeEngine(options_.seed * 101 + i * 17 + 1),
           .mount = aircraft_.mounts[i],
           .startAt = -1.0,
           .trim = i == 0 ? 1.0 : 1.0 + 0.012 * rng_.bipolar(),
           .air = DelayLine(longestAir_ * kSampleRate + 256.0),
           .absorption = {},
           .ground = {OnePole(kGroundTreble), OnePole(kGroundTreble)},
           .bounce = {},
           .shocks = {},
           .shadow = {OnePole(1800.0), OnePole(1800.0)},
           .paths = {},
           .scintillation = {Drift(churn, rng_), Drift(churn, rng_), Drift(churn, rng_), Drift(0.2 * churn, rng_)},
           .shimmer = Drift(churn, rng_),
           .splitLow = {OnePole(500.0), OnePole(500.0)},
           .splitHigh = {OnePole(2500.0), OnePole(2500.0)},
           .turbulence = {},
           .skin = {},
           .leak = {OnePole(900.0), OnePole(820.0)},
           .stems = {}};
    for (int e = 0; e < 2; ++e) {
      u.paths[e].ear = ears_[e];
      u.paths[e + 2].ear = {ears_[e].x, ears_[e].y, -ears_[e].z};  // image below the ground
      for (Shelf& s : u.skin[e]) s.set(e == 0 ? 1100.0 : 1000.0, e == 0 ? 380.0 : 350.0);
    }
    units_.push_back(std::move(u));
  }
}

// ------------------------------------------------------------------ controls

void Scene::start() {
  double delay = 0.0;
  for (Unit& u : units_) {
    if (u.engine->telemetry().phase == Phase::Running) continue;
    u.startAt = time_ + delay;
    delay += 0.45 * aircraft_.startSeconds;
  }
}

void Scene::startOne(std::size_t engine) { units_.at(engine).startAt = time_; }

void Scene::setStarter(std::size_t engine, bool on) {
  units_.at(engine).startAt = -1.0;
  units_.at(engine).engine->setStarter(on);
}

void Scene::setFuel(std::size_t engine, bool on) {
  units_.at(engine).startAt = -1.0;
  units_.at(engine).engine->setFuel(on);
}

Telemetry Scene::telemetry(std::size_t engine) const {
  const Unit& u = units_.at(engine);
  Telemetry t = u.engine->telemetry();
  if (u.startAt >= 0.0) t.automatic = true;
  return t;
}

void Scene::adopt(Scene& other) {
  if (other.aircraft_.id != aircraft_.id) return;
  const FlushDenormals guard;
  for (std::size_t i = 0; i < units_.size(); ++i) {
    units_[i].engine = std::move(other.units_[i].engine);
    units_[i].trim = other.units_[i].trim;
    units_[i].startAt = other.units_[i].startAt < 0.0 ? -1.0 : time_ + std::max(0.0, other.units_[i].startAt - other.time_);
  }
  throttle_ = other.throttle_;
  stemGain_ = gainFrom_ = gainTo_ = other.stemGain_;
  // The engines live through this time in an instant, so not from far away.
  if (options_.distance < 100.0) fillAir(time_);
}

void Scene::stop() {
  for (Unit& u : units_) {
    u.startAt = -1.0;
    u.engine->stop();
  }
}

void Scene::setThrottle(double throttle) {
  throttle_ = clamp01(throttle);
  for (Unit& u : units_) u.engine->setThrottle(clamp01(throttle_ * u.trim));
}

void Scene::setSpecial(bool on) {
  for (Unit& u : units_) u.engine->setSpecial(on);
}

void Scene::setStemGain(Stem stem, double gain) {
  stemGain_[static_cast<std::size_t>(stem)] = gain;
  if (!rendered_) gainFrom_ = gainTo_ = stemGain_;
}

void Scene::settle(double throttle, double at) {
  const FlushDenormals guard;
  gainFrom_ = gainTo_ = stemGain_;
  setThrottle(throttle);
  for (Unit& u : units_) {
    u.startAt = -1.0;
    u.engine->settle(u.engine->throttle(), airspeed());
  }
  fillAir(at);
}

// Sound takes time to arrive: fill the air with what is still under way at `at`,
// and a tenth of a second more. Without it a listener who has just walked here
// would hear nothing at first, and then everything at once.
void Scene::fillAir(double at) {
  if (options_.view == View::Cockpit) return;
  double late = 0.0;
  for (Unit& u : units_) {
    updatePaths(u, at, true);
    for (const Path& p : u.paths) late = std::max(late, p.delay);
  }
  time_ = at - std::ceil((late + 0.1 * kSampleRate) / kBlock) * kBlock * kDt;
  while (time_ < at - 0.5 * kBlock * kDt) {
    for (Unit& u : units_) emit(u, kBlock);
    time_ += kBlock * kDt;
  }
  time_ = at;
  for (Unit& u : units_) updatePaths(u, time_, true);
}

// ------------------------------------------------------------------ geometry

// The first pass comes in from the far distance. After that passes alternate
// direction, so the track is continuous and the distance never jumps; only the
// heading flips, far away and faded out.
Vec3 Scene::aircraftPosition(double t) const {
  if (options_.view != View::Flyby) return {};
  const double cycle = t / passSeconds_;
  const double whole = std::max(0.0, std::floor(cycle));
  const double x = (2.0 * (cycle - whole) - 1.0) * halfSpan_;
  return {heading(t) * x, aircraft_.flybyOffset, options_.distance};
}

double Scene::heading(double t) const {
  if (options_.view != View::Flyby) return 1.0;
  return t < 0.0 || static_cast<long long>(std::floor(t / passSeconds_)) % 2 == 0 ? 1.0 : -1.0;
}

double Scene::passFade(double t) const {
  if (options_.view != View::Flyby) return 1.0;
  const double cycle = t / passSeconds_;
  if (cycle < 0.5) return 1.0;
  const double place = cycle - std::floor(cycle);
  return smoothstep(0.0, 0.08, place) * smoothstep(0.0, 0.08, 1.0 - place);
}

// From the ramp and from the cockpit, the aircraft is standing on its brakes.
double Scene::airspeed() const { return options_.view == View::Flyby ? options_.speed : 0.0; }

double Scene::distance() const {
  if (options_.view == View::Cockpit) return 0.0;
  return (aircraftPosition(time_) - ears_[0]).length();
}

double Scene::overheadSeconds() const {
  return 0.5 * passSeconds_ + std::hypot(options_.distance, aircraft_.flybyOffset) / kSoundSpeed;
}

// ----------------------------------------------------------------- rendering

void Scene::render(std::span<StereoFrame> out) {
  const FlushDenormals guard;
  // Engines work in fixed blocks; hand out whatever size the caller wants.
  std::size_t done = 0;
  while (done < out.size()) {
    if (carried_ == 0) {
      renderBlock(carry_);
      carried_ = kBlock;
    }
    const std::size_t n = std::min(carried_, out.size() - done);
    std::copy_n(carry_.begin() + static_cast<std::ptrdiff_t>(kBlock - carried_), n, out.begin() + static_cast<std::ptrdiff_t>(done));
    carried_ -= n;
    done += n;
  }
}

void Scene::renderBlock(std::span<StereoFrame> out) {
  std::fill(out.begin(), out.end(), StereoFrame{});
  rendered_ = true;
  gainFrom_ = gainTo_;  // mutes take a few milliseconds, or they would click
  for (std::size_t k = 0; k < kStemCount; ++k)
    gainTo_[k] = std::abs(stemGain_[k] - gainTo_[k]) < 1e-4 ? stemGain_[k] : lerp(gainTo_[k], stemGain_[k], 0.25);
  for (Unit& u : units_) {
    if (u.startAt >= 0.0 && time_ >= u.startAt) {
      u.engine->start();
      u.startAt = -1.0;
    }
    if (options_.view == View::Cockpit) renderCockpit(u, out);
    else renderOutside(u, out);
  }
  if (options_.view == View::Cockpit) {
    for (StereoFrame& f : out) {  // four-line feedback network, a few ms across
      static constexpr std::array<std::size_t, 4> lengths = {151, 223, 331, 449};
      std::array<double, 4> r;
      for (std::size_t i = 0; i < 4; ++i) r[i] = roomDamping_[i].low(room_[i].at(lengths[i]));
      const double half = 0.5 * (r[0] + r[1] + r[2] + r[3]);
      for (std::size_t i = 0; i < 4; ++i) room_[i].push((i % 2 == 0 ? f.left : f.right) + 0.62 * (half - r[i]));
      const double left = f.left + 0.35 * (r[1] - r[2]), right = f.right + 0.35 * (r[0] - r[3]);
      // Ears a hand's breadth apart hear the same bass, wherever in the room it comes from.
      const double mid = 0.5 * (left + right), side = betweenEars_.high(0.5 * (left - right));
      f = {mid + side, mid - side};
    }
  }
  time_ += kBlock * kDt;
}

void Scene::emit(Unit& u, std::size_t frames) {
  const Vec3 mid = (ears_[0] + ears_[1]) * 0.5;
  const double h = heading(time_);
  const Vec3 at = aircraftPosition(time_) + Vec3{u.mount.x * h, u.mount.y * h, u.mount.z};
  const Vec3 away = mid - at;
  const double range = std::max(0.1, away.length());
  Aspect aspect;
  aspect.toListener = {away.x * h / range, away.y * h / range, away.z / range};
  aspect.airspeed = airspeed();
  const std::span<StemFrame> stems(u.stems.data(), frames);
  u.engine->process(stems, aspect);
  // A source is louder ahead of its flight and softer behind. The propeller and
  // jet models know this already, but for one term of the jet's.
  const double closing = std::max(0.2, 1.0 - aspect.airspeed / kSoundSpeed * aspect.toListener.x);
  Gains flight;
  flight.fill(1.0 / square(closing));
  flight[static_cast<std::size_t>(Stem::Propeller)] = 1.0;
  flight[static_cast<std::size_t>(Stem::Jet)] = 1.0 / std::sqrt(closing);
  for (std::size_t n = 0; n < frames; ++n) {
    const double f = static_cast<double>(n + 1) / static_cast<double>(frames);
    double sum = 0.0;
    for (std::size_t k = 0; k < kStemCount; ++k) sum += lerp(gainFrom_[k], gainTo_[k], f) * lerp(u.flight[k], flight[k], f) * stems[n].pa[k];
    u.air.push(sum);
  }
  u.flight = flight;
}

// Solves t = te + |ear - source(te)| / c for the emission time te, which gives
// Doppler shift, its asymmetry and the fall with distance in one stroke.
void Scene::updatePaths(Unit& u, double t, bool jump) {
  for (Path& p : u.paths) {
    const auto line = [&](double when) {
      const double h = heading(when);
      return aircraftPosition(when) + Vec3{u.mount.x * h, u.mount.y * h, u.mount.z} - p.ear;
    };
    const auto range = [&](double when) { return line(when).length(); };
    double lag = jump ? range(t) / kSoundSpeed : p.delay * kDt;
    for (int i = 0; i < (jump ? 40 : 6); ++i) lag = range(t - lag) / kSoundSpeed;
    p.delay = lag * kSampleRate;
    p.gain = passFade(t - lag) / std::max(1.0, lag * kSoundSpeed);
    if (p.ear.z < 0.0) p.gain *= options_.view == View::Flyby ? turfReflection(line(t - lag).z / (lag * kSoundSpeed)) : kGroundReflection;
  }
}

Block Scene::Bounce::process(const Block& x, double spread) {
  recent.push(x);
  const auto echo = [&](double late) {
    const auto whole = static_cast<std::size_t>(late);
    Block out = recent.last(whole);
    const Block next = recent.last(whole + 1);
    for (std::size_t n = 0; n < kBlock; ++n) out[n] = lerp(out[n], next[n], late - static_cast<double>(whole));
    return out;
  };
  const Block top = echo(2.0 * spread), high = echo(1.38 * spread), low = echo(0.62 * spread);
  Block out, rest;
  for (std::size_t n = 0; n < kBlock; ++n) {
    out[n] = 0.17 * (x[n] + top[n]) + 0.33 * (low[n] + high[n]);
    rest[n] = treble.high(0.6 * (high[n] - low[n]) + 0.1 * (top[n] - x[n]));
  }
  // Of the lengths tried, those with which every aircraft on its stand comes closest
  // to what a row of independent sources as tall as the real one would give. None may
  // be shorter than a block.
  static constexpr std::array<std::size_t, 3> lengths = {89, 107, 139};
  for (std::size_t i = 0; i < 3; ++i) {
    const Block old = scatter[i].last(lengths[i] - kBlock);
    Block in;
    for (std::size_t n = 0; n < kBlock; ++n) in[n] = flushed(rest[n] + 0.5 * old[n]), rest[n] = old[n] - 0.5 * in[n];
    scatter[i].push(in);
  }
  for (std::size_t n = 0; n < kBlock; ++n) out[n] += rest[n];
  return out;
}

void Scene::renderOutside(Unit& u, std::span<StereoFrame> out) {
  const bool first = u.paths[0].delay == 0.0;
  if (first) updatePaths(u, time_, true);
  const std::array<Path, 4> from = u.paths;
  updatePaths(u, time_ + kBlock * kDt, false);

  const double metres = u.paths[0].delay * kDt * kSoundSpeed;
  const double wander = options_.stillAir ? 0.0 : pathWander(metres);
  std::array<double, 2> near;
  for (std::size_t e = 0; e < 2; ++e) {
    u.absorption[e].setDistance(metres);
    // Head shadow: the ear turned away loses level and treble.
    const double difference = (u.paths[1 - e].delay - u.paths[e].delay) * kDt * kSoundSpeed / kEarSpacing;
    near[e] = 0.5 + 0.5 * std::clamp(difference, -1.0, 1.0);
  }

  // The bounce off the ground takes a longer way, by an amount that differs from
  // top to bottom of the source: 0.29 of its size, RMS, makes 2 h / r times as much
  // difference to the path. It also changes with every eddy, but that is a wander
  // and not a blur. Blurred for it as well, distant exhausts rang like a gong.
  const double apart = 0.6 * wander;
  const double spread = std::min(200.0, 1.5 * 2.0 * kEarHeight * 0.29 * aircraft_.sourceSize / metres / kSoundSpeed * kSampleRate);
  const double lead = spread + kSampleRate / (kTwoPi * kGroundTreble);  // by which the two steps below are late
  const double shimmer = apart * u.shimmer.step(rng_) / kSoundSpeed * kSampleRate;
  for (std::size_t k = 2; k < 4; ++k) u.paths[k].wander = shimmer;

  // Focusing and defocusing by eddies: next to none in the bass, up to deep fades
  // in the treble, the same for both ears (variance of log amplitude after Rytov,
  // levelling off at strong depth). Eddies one Fresnel zone wide focus best, metres
  // from afar (Tatarskii). A source larger than that averages it out.
  // They come and go with the wind and as the line of sight sweeps across them: fast
  // abeam, hardly at all while the aircraft is still coming. That line hangs on the
  // listener, so the mean square of its speed is a third of what it is at the far end.
  const Vec3 line = aircraftPosition(time_ - u.paths[0].delay * kDt) - ears_[0];
  const double sweep = std::hypot(4.0, 0.58 * airspeed() * std::hypot(line.y, line.z) / line.length());
  const auto rate = [&](double eddy) { return sweep / (std::numbers::sqrt2 * kPi * eddy); };
  static constexpr std::array<double, 3> centres = {250.0, 1100.0, 4000.0};
  u.scintillation[3].set(0.2 * rate(kEddy));
  const double slow = u.scintillation[3].step(rng_);
  for (std::size_t b = 0; b < 3; ++b) {
    const double weak = 0.5 * square(kTwoPi * centres[b] / kSoundSpeed * wander);
    const double eddy = std::max(kEddy, std::sqrt(metres * kSoundSpeed / (kTwoPi * centres[b])));
    const double sigma = std::sqrt(weak / (1.0 + weak / 0.41)) / std::hypot(1.0, aircraft_.sourceSize / eddy);
    u.scintillation[b].set(rate(eddy));
    u.turbulence[b].to(std::exp(sigma * (0.8 * u.scintillation[b].step(rng_) + 0.6 * slow) - sigma * sigma));
    if (first) u.turbulence[b].jump(u.turbulence[b].target());
  }

  const bool crackles = u.engine->crackles();
  if (crackles) {
    // Direct and reflected waves each steepen by their own strength. Where the
    // two pile up, near the ground, the sum is stronger than either: undo that.
    const double piled = std::sqrt(std::max(1.0, u.totalPower / std::max(u.directPower, 1e-12)));
    for (ShockFormer& s : u.shocks) s.set(steepeningPerPascal(12.0, std::clamp(metres, 12.0, 150.0)) / piled, std::sqrt(u.totalPower));
  }
  double directSum = 0.0, totalSum = 0.0;

  // Emit with the pre-block state of `air`, then read back what arrives meanwhile.
  emit(u, kBlock);
  const auto ray = [&](std::size_t k, double early) {
    const Path &a = from[k], &b = u.paths[k];
    Block delay;
    for (std::size_t n = 0; n < kBlock; ++n) {
      const double newest = static_cast<double>(kBlock - 1 - n);  // the block is already in the line
      delay[n] = std::max(0.0, lerp(a.delay + a.wander, b.delay + b.wander, static_cast<double>(n + 1) / kBlock) - early) + newest;
    }
    Block sound = SincReader::read(u.air, delay);
    for (std::size_t n = 0; n < kBlock; ++n) sound[n] *= lerp(a.gain, b.gain, static_cast<double>(n + 1) / kBlock);
    return sound;
  };
  const std::array<Block, 3> gust = {u.turbulence[0].block(), u.turbulence[1].block(), u.turbulence[2].block()};
  for (std::size_t e = 0; e < 2; ++e) {
    const Block direct = ray(e, 0.0);
    Block bounce = ray(e + 2, lead);
    for (double& v : bounce) v = u.ground[e].low(v);
    bounce = u.bounce[e].process(bounce, spread);
    Block ear;
    for (std::size_t n = 0; n < kBlock; ++n) ear[n] = direct[n] + bounce[n];
    ear = u.absorption[e].process(ear);
    if (e == 0)
      for (std::size_t n = 0; n < kBlock; ++n) directSum += square(direct[n]), totalSum += square(ear[n]);
    if (crackles) u.shocks[e].process(ear, metres);
    const double bass = lerp(0.82, 1.0, near[e]), treble = lerp(0.35, 1.0, near[e]);
    for (std::size_t n = 0; n < kBlock; ++n) {
      const double low = u.splitLow[e].low(ear[n]), middle = u.splitHigh[e].low(ear[n] - low);
      const double sound = gust[0][n] * low + gust[1][n] * middle + gust[2][n] * (ear[n] - low - middle);
      const double muffled = u.shadow[e].low(sound);
      (e == 0 ? out[n].left : out[n].right) += muffled * bass + (sound - muffled) * treble;
    }
  }
  const double a = u.totalPower == 0.0 ? 1.0 : smoothingCoeff(0.15, kBlock * kDt);
  u.directPower += a * (directSum * square(metres) / kBlock - u.directPower);
  u.totalPower += a * (totalSum * square(metres) / kBlock - u.totalPower);
}

void Scene::renderCockpit(Unit& u, std::span<StereoFrame> out) {
  const Vec3 away = aircraft_.cockpit - u.mount;
  const double range = std::max(1.0, away.length());
  Aspect aspect;
  aspect.toListener = away * (1.0 / range);
  aspect.airspeed = airspeed();
  u.engine->process(u.stems, aspect);

  const double isolation = dbToGain(-aircraft_.cockpitIsolationDb);
  const double side = std::clamp(u.mount.y / 8.0, -0.35, 0.35);
  const std::array<double, 2> pan = {(1.0 + side) / range, (1.0 - side) / range};
  for (std::size_t n = 0; n < out.size(); ++n) {
    const double f = static_cast<double>(n + 1) / static_cast<double>(out.size());
    const auto stem = [&](std::size_t k) { return lerp(gainFrom_[k], gainTo_[k], f) * u.stems[n].pa[k]; };
    double airborne = 0.0;
    for (std::size_t k = 0; k < kStemCount; ++k)
      if (static_cast<Stem>(k) != Stem::Mechanical) airborne += stem(k);
    // Skins stop more and more towards the treble (mass law), until stiffness and
    // leaks set a floor; the engine mounts carry the mechanical noise in regardless.
    const double structure = stem(static_cast<std::size_t>(Stem::Mechanical));
    std::array<double, 2> ear;
    for (std::size_t e = 0; e < 2; ++e)
      ear[e] = pan[e] * isolation * (u.skin[e][1].process(u.skin[e][0].process(airborne)) + 1.6 * u.leak[e].low(structure) + 0.3 * structure);
    out[n].left += ear[0];
    out[n].right += ear[1];
  }
}

// -------------------------------------------------------------------- output

void Output::process(std::span<StereoFrame> frames) {
  const FlushDenormals guard;
  for (StereoFrame& f : frames) {
    const double power = 0.5 * (square(weightingL_.process(f.left)) + square(weightingR_.process(f.right)));
    if (!primed_) level_ = power, primed_ = true;
    static const double quick = smoothingCoeff(0.12);
    level_ = flushed(level_ + quick * (power - level_));

    // One log per sample would be waste; the level moves slowly enough.
    if (head_ % 16 == 0) {
      // Falling, the hand follows in decibels: a fall of any size is over in the
      // same time. In terms of power it would lag seconds behind a big one.
      const double now = 10.0 * std::log10(level_ + 1e-14);
      static const double ease = smoothingCoeff(0.6, 16.0 * kDt);
      if (ride_ == 0.0) levelDb_ = now;
      levelDb_ += (now > levelDb_ ? 1.0 : ease) * (now - levelDb_);
      const double lift = std::clamp((referenceDb_ - levelDb_) * (1.0 - 1.0 / ratio_), -12.0, 26.0);
      rideTarget_ = dbToGain(kTargetDb - referenceDb_ + lift);
      if (ride_ == 0.0) ride_ = rideTarget_;
    }
    ride_ += 0.004 * (rideTarget_ - ride_);

    const StereoFrame in{f.left * ride_, f.right * ride_};
    const std::size_t slot = head_ % kLookahead;
    const StereoFrame delayed = delay_[slot];
    delay_[slot] = in;
    const double leaving = std::exchange(peaks_[slot], std::max(std::abs(in.left), std::abs(in.right)));
    ++head_;
    if (peaks_[slot] >= peak_) peak_ = peaks_[slot];
    else if (leaving == peak_) peak_ = *std::max_element(peaks_.begin(), peaks_.end());  // only when the highest has gone
    const double ceiling = peak_ > 0.9 ? 0.9 / peak_ : 1.0;
    limiter_ += (ceiling < limiter_ ? 0.06 : 0.0002) * (ceiling - limiter_);
    f.left = std::clamp(delayed.left * limiter_, -0.98, 0.98);
    f.right = std::clamp(delayed.right * limiter_, -0.98, 0.98);
  }
}

double referenceLevel(const Aircraft& aircraft, const SceneOptions& options) {
  Aircraft solo = aircraft;
  solo.mounts.resize(1);
  SceneOptions still = options;
  still.stillAir = true;
  const auto listen = [&](bool reheat) {
    Scene scene(solo, still);
    scene.setSpecial(reheat);
    std::vector<StereoFrame> audio;
    if (options.view == View::Flyby) {
      scene.settle(aircraft.flybyThrottle, scene.overheadSeconds() - 0.8);
      audio.resize(static_cast<std::size_t>(1.6 * kSampleRate));
    } else {
      scene.settle(1.0);
      audio.resize(static_cast<std::size_t>(0.8 * kSampleRate));
    }
    scene.render(audio);
    return loudestMoment(audio, 0.4);
  };
  // Halfway in decibels, or reheat would be squashed by the limiter.
  const double level = aircraft.hasReheat() ? std::sqrt(listen(false) * listen(true)) : listen(false);
  return level * std::sqrt(static_cast<double>(aircraft.mounts.size()));
}

double loudestMoment(std::span<const StereoFrame> audio, double seconds) {
  Loudness left, right;
  const auto window = std::clamp<std::size_t>(static_cast<std::size_t>(seconds * kSampleRate), 1, std::max<std::size_t>(1, audio.size()));
  double loudest = 0.0, sum = 0.0;
  std::size_t n = 0;
  for (const StereoFrame& f : audio) {
    sum += 0.5 * (square(left.process(f.left)) + square(right.process(f.right)));
    if (++n == window) loudest = std::max(loudest, sum / static_cast<double>(n)), n = 0, sum = 0.0;
  }
  return std::sqrt(loudest);
}

}  // namespace aero
