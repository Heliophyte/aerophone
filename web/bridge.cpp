// The cockpit as the web page sees it: the same engines, coach, levels and rules
// as src/cockpit.cpp, behind a handful of C functions. JavaScript turns the knobs,
// draws what state() says and hands the sound to the browser. It decides nothing.
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coach.hpp"
#include "scene.hpp"
#include "spectrum.hpp"

#ifdef __wasm__
#define WEB(name) extern "C" __attribute__((export_name(#name)))
#else
#define WEB(name) extern "C"  // the same code on the desk, to compare the two
#endif

namespace aero {
namespace {

// What the page needs to draw an engine from the front. Blade counts and turning
// directions repeat src/catalog.cpp and docs/ENGINES.md; web/test.mjs holds the
// counts against the facts of each aircraft. The directions are from memory.
struct Face {
  const char* id;
  const char* mark;  // painted on the stand, as on a real apron
  const char* kind;
  int blades;        // fan or first compressor stage, or propeller
  int vanes;         // that stand still ahead of the fan
  bool clockwise;    // seen from the front
};
constexpr Face kFaces[] = {
    {"cessna172", "172", "flat", 2, 0, false},      {"rotax912", "P92", "flat", 3, 0, false},
    {"sr22", "SR22", "flat", 3, 0, false},          {"beaver", "DHC2", "radial", 2, 0, false},
    {"corsair", "F4U", "radial", 3, 0, false},      {"spitfire", "MK9", "vee", 4, 0, false},
    {"mustang", "P51", "vee", 4, 0, false},         {"nieuport28", "N28", "rotary", 2, 0, false},
    {"b737", "737", "fan", 24, 0, false},           {"b757", "757", "fan", 22, 0, true},
    {"b777", "777", "fan", 22, 0, false},           {"b777x", "779", "fan", 16, 0, false},
    {"a380", "380", "fan", 24, 0, true},            {"a350", "350", "fan", 22, 0, true},
    {"b747", "747", "fan", 38, 0, false},           {"b787", "788", "fan", 18, 0, true},
    {"b727", "727", "jet", 27, 19, false},          {"concorde", "SST", "jet", 31, 5, true},
    {"f104", "104", "jet", 21, 20, false},          {"f16", "F16", "jet", 32, 20, false},
    {"pc12", "PC12", "turboprop", 4, 0, false},     {"c130", "C130", "turboprop", 4, 0, false},
    {"tu95", "TU95", "contra", 4, 0, false},        {"huey", "UH1", "rotor", 2, 0, false},
    {"v1", "V1", "pulse", 0, 0, false},
};

const Face& faceOf(const Aircraft& a) {
  return *std::find_if(std::begin(kFaces), std::end(kFaces) - 1, [&](const Face& f) { return a.id == f.id; });
}

// "10 611 rpm" in the facts of an aircraft, as a number; 0 if there is none.
double ratedRpm(const Aircraft& a) {
  for (const Fact& f : a.facts) {
    if (f.label != "N1 100 %" && f.label != "100 %") continue;
    double rpm = 0.0;
    for (char c : f.value) {
      if (std::isdigit(static_cast<unsigned char>(c))) rpm = 10.0 * rpm + (c - '0');
      else if (c != ' ') break;
    }
    return rpm;
  }
  return 0.0;
}

// ---------------------------------------------------------------------- JSON

class Json {
 public:
  Json& open(char bracket) { return comma(), text_ += bracket, first_ = true, *this; }
  Json& close(char bracket) { return text_ += bracket, first_ = false, *this; }
  Json& key(const char* name) { return comma(), quote(name), text_ += ':', first_ = true, *this; }
  Json& put(const std::string& s) { return comma(), quote(s), *this; }
  Json& put(const char* s) { return put(std::string(s)); }
  Json& put(bool b) { return comma(), text_ += b ? "true" : "false", *this; }
  Json& put(double v) {
    char digits[32];
    std::snprintf(digits, sizeof digits, "%.6g", std::isfinite(v) ? v : 0.0);
    return comma(), text_ += digits, *this;
  }
  Json& put(int v) { return put(static_cast<double>(v)); }
  Json& put(std::size_t v) { return put(static_cast<double>(v)); }
  template <class T>
  Json& pair(const char* name, const T& value) { return key(name).put(value); }
  const std::string& text() const { return text_; }

 private:
  void comma() {
    if (!first_) text_ += ',';
    first_ = false;
  }
  void quote(const std::string& s) {
    text_ += '"';
    for (char c : s) {
      if (c == '"' || c == '\\') text_ += '\\';
      text_ += static_cast<unsigned char>(c) < ' ' ? ' ' : c;
    }
    text_ += '"';
  }
  std::string text_;
  bool first_ = true;
};

// ------------------------------------------------------------------- wording

std::string capital(std::string text) {
  text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
  return text;
}

// The coach talks of keys and of switches by their real names. The page has buttons
// that say Starter and Fuel, with those names in small print, and lights up the one it
// means: "TOO HOT!  f: fuel off" becomes "TOO HOT! Fuel off".
std::string forButtons(const Telemetry& engine, const StartGuide& guide) {
  const std::string fuel = capital(guide.lamp);
  if (!engine.automatic) {
    if (engine.advice == Advice::Rest) return "Press Starter. " + fuel + (fuel.ends_with('s') ? " come" : " comes") + " a little later.";
    if (engine.advice == Advice::FuelNow) return (engine.phase == Phase::Off ? "Press " + fuel + " first." : "NOW press " + fuel + "!");
    if (engine.advice == Advice::StarterNow) return "NOW press Starter!";
    if (engine.advice == Advice::Idle) return "Running.";
  }
  std::string text = coach(engine, guide).text;
  const auto swap = [&text](const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
  };
  swap(", a finger on f", ", a finger on " + fuel);
  swap("  Press space: the starter blows", " Press Starter, it blows");
  swap("the yellow line", "the yellow mark");  // the lever has a yellow line of its own
  for (const char* key : {"  space: ", "  f: ", "  x: "}) {
    const std::size_t at = text.find(key);
    if (at != std::string::npos) text = text.substr(0, at + 1) + capital(text.substr(at + std::char_traits<char>::length(key)));
  }
  return text;
}

std::string engineName(const Aircraft& a, std::size_t i) {
  if (a.mounts.size() == 1) return "The engine";
  if (a.leftRight) return i == 0 ? "Left engine" : "Right engine";
  return "Engine " + std::to_string(i + 1);
}

// For devices that insist on a rate of their own: the sound between the samples,
// out of the sixteen around that place.
class Between {
 public:
  Between() {
    for (std::size_t p = 0; p <= kPhases; ++p) {
      double total = 0.0;
      for (std::size_t i = 0; i < kTaps; ++i) {
        const double x = static_cast<double>(i) - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
        const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(kPi * 0.92 * x) / (kPi * 0.92 * x);
        total += weight_[p][i] = std::abs(x) < kTaps / 2 ? sinc * square(std::cos(kPi * x / kTaps)) : 0.0;
      }
      for (double& w : weight_[p]) w /= total;
    }
  }
  void push(const StereoFrame& f) {
    std::shift_left(near_.begin(), near_.end(), 1);
    near_.back() = f;
  }
  // `at`: 0 to 1, from the eighth to the ninth of them.
  StereoFrame read(double at) const {
    const double phase = at * kPhases;
    const auto p = std::min(static_cast<std::size_t>(phase), kPhases - 1);
    StereoFrame out{};
    for (std::size_t i = 0; i < kTaps; ++i) {
      const double w = lerp(weight_[p][i], weight_[p + 1][i], phase - static_cast<double>(p));
      out.left += w * near_[i].left, out.right += w * near_[i].right;
    }
    return out;
  }

 private:
  static constexpr std::size_t kTaps = 16, kPhases = 256;
  std::array<std::array<double, kTaps>, kPhases + 1> weight_{};
  std::array<StereoFrame, kTaps> near_{};
};

// -------------------------------------------------------------------- cockpit

class Cockpit {
 public:
  enum class Engines { Cold, Running, AsTheyAre };

  // The first scene is ready before anyone asks for sound.
  void open(std::size_t aircraft, bool running) {
    index_ = std::min(aircraft, all().size() - 1);
    change(running ? Engines::Running : Engines::Cold);
    build();
  }

  void setRate(double deviceRate) { step_ = kSampleRate / deviceRate; }
  // Nobody is listening, so there is nothing to fade out first.
  void hurry() {
    if (pending_) fade_ = 0.0, build();
  }

  // Controls work on the engines you hear. If those are on their way out, the new
  // ones get what they missed when they come.
  void setLever(double t) {
    lever_ = clamp01(t), raised_ = false;
    if (!replacing()) scene_->setThrottle(lever_);
  }
  void setSpecial(bool on) {
    special_ = on && !all()[index_].special.empty();
    if (!replacing()) scene_->setSpecial(special_);
  }
  void setMute(std::size_t stem, bool on) {
    muted_.at(stem) = on;
    if (!replacing()) scene_->setStemGain(static_cast<Stem>(stem), on ? 0.0 : 1.0);
  }
  void select(int engine) { selected_ = std::clamp(engine, kTogether, static_cast<int>(engines()) - 1); }
  // One engine, or kTogether: the same switch moves on every engine that has yet to run,
  // at the same moment, and on all of them once they all do.
  void act(char control, int engine) {
    asks_ = false;
    if (replacing()) return waiting_.push_back({control, engine});
    Scene& s = *scene_;
    if (control == 'a') {  // engines someone is starting by hand go to the crew
      if (crewed()) return setLever(0.0), s.stop();
      if (selected_ != kTogether) return s.start();  // as real crews do, one after another
      for (const std::size_t i : reach(kTogether)) s.startOne(i);
      return;
    }
    const bool on = !shows(control, engine);
    for (const std::size_t i : reach(engine)) control == 's' ? s.setStarter(i, on) : s.setFuel(i, on);
  }

  // Another aircraft: cold, unless one of these engines is running.
  void setAircraft(std::size_t index) {
    const bool running = view_ == View::Flyby || anyRun();
    index_ = std::min(index, all().size() - 1);
    lever_ = view_ == View::Flyby ? all()[index_].flybyThrottle : 0.0;
    special_ = false;
    selected_ = std::min(selected_, 0);
    most_ = kNoLimit;
    before_ = 0.0, asks_ = false, raised_ = view_ == View::Flyby;
    waiting_.clear();
    change(running ? Engines::Running : Engines::Cold);
  }

  // Nothing flies past on engines that stand still. Asked for that, everything stays as
  // it is, and state() says so until fly() or something else is chosen.
  void setView(View view) {
    asks_ = view == View::Flyby && view_ != view && !allRun();
    if (view == view_ || asks_) return;
    const Engines engines = allRun() ? Engines::Running : (replacing() ? *pending_ : Engines::AsTheyAre);
    if (view_ == View::Flyby) lever_ = before_;  // the lever was moved for the pass only
    raised_ = view == View::Flyby && lever_ < 0.3;
    if (view == View::Flyby) before_ = lever_;
    if (raised_) lever_ = all()[index_].flybyThrottle;
    view_ = view;
    change(engines);
  }
  void fly() {
    if (view_ == View::Flyby) return;
    change(Engines::Running);
    waiting_.clear();
    setView(View::Flyby);
  }

  // The same aircraft afresh, standing cold or idling.
  void restart(bool running) {
    lever_ = view_ == View::Flyby ? all()[index_].flybyThrottle : 0.0;
    special_ = asks_ = false;
    waiting_.clear();
    change(running || view_ == View::Flyby ? Engines::Running : Engines::Cold);
  }
  void setSeed(std::uint64_t seed) {
    seed_ = seed;
    change(anyRun() || view_ == View::Flyby ? Engines::Running : Engines::Cold);
  }
  // For a device that cannot keep up: only so many engines, all running as before.
  void setMost(std::size_t engines) {
    most_ = std::max<std::size_t>(1, engines);
    selected_ = std::min(selected_, 0);
    change(anyRun() || view_ == View::Flyby ? Engines::Running : Engines::Cold);
  }

  // The next render() has a scene to build first, which takes a moment. By then
  // the old one has faded out, and what is in the browser's hands is silence.
  bool aboutToBuild() const { return pending_ && fade_ <= 0.0; }

  // Interleaved stereo at the rate of the device.
  const float* render(std::size_t frames) {
    if (out_.size() < 2 * frames) out_.resize(2 * frames);
    if (aboutToBuild()) build();
    for (std::size_t n = 0; n < frames; ++n) {
      StereoFrame f;
      if (step_ == 1.0) {
        f = next();
      } else {
        for (at_ += step_; at_ >= 1.0; at_ -= 1.0) near_.push(next());
        f = near_.read(at_);
      }
      out_[2 * n] = static_cast<float>(f.left), out_[2 * n + 1] = static_cast<float>(f.right);
    }
    return out_.data();
  }

  const char* state();

  // 25 Hz to 12.5 kHz in steps fine enough to tell the teeth of a buzz-saw apart,
  // which are 40 to 90 Hz from one another. Each 0 to 1, over 72 dB.
  const float* spectrum() {
    heard_.resize(kHistory);
    for (std::size_t i = 0; i < kHistory; ++i) heard_[i] = history_[(historyHead_ + i) % kHistory];
    const Spectrum s = analyze(heard_, kHistory);
    for (std::size_t i = 0; i < kBands; ++i) {
      const double centre = 25.0 * std::pow(2.0, static_cast<double>(i) / kBandsPerOctave);
      const double half = std::max(centre * 0.5 / kBandsPerOctave * std::numbers::ln2, 0.6 * s.binHz);
      const double db = 10.0 * std::log10(s.bandPower(centre - half, centre + half) + 1e-12);
      bands_[i] = static_cast<float>(std::max(clamp01((db + 88.0) / 72.0), bands_[i] - 0.06));  // falls back slowly, like a meter
    }
    return bands_.data();
  }
  static constexpr std::size_t kBandsPerOctave = 24, kBands = 9 * kBandsPerOctave + 1;

  double reference(std::size_t index, View view) const {
    SceneOptions o;
    o.view = view;
    return referenceLevel(all().at(index), o);
  }
  // How loud each aircraft gets takes up to a second to find out, so the build
  // asks once and the page brings the answers along: three views of each.
  void setReference(std::size_t index, std::size_t view, double pascals) {
    references_.resize(3 * all().size(), 0.0);
    references_.at(3 * index + view) = pascals;
  }

 private:
  static constexpr std::size_t kHistory = 8192, kNoLimit = 99;
  static constexpr int kTogether = -1;
  // On the desk (Output::kRatio) a 757 idles 21 dB below full power. From the
  // loudspeaker of a phone that is silence, so here it is brought up by 6 dB.
  static constexpr double kRatio = 2.5;
  static const std::vector<Aircraft>& all() { return catalog(); }

  std::size_t engines() const { return std::min(all()[index_].mounts.size(), most_); }
  std::size_t runningEngines() const {
    std::size_t n = 0;
    for (std::size_t i = 0; i < scene_->engineCount(); ++i) n += scene_->telemetry(i).phase == Phase::Running;
    return n;
  }

  // Whether other engines are about to take the place of these.
  bool replacing() const { return pending_ && *pending_ != Engines::AsTheyAre; }
  bool anyRun() const { return replacing() ? *pending_ == Engines::Running : runningEngines() > 0; }
  bool allRun() const { return replacing() ? *pending_ == Engines::Running : runningEngines() == scene_->engineCount(); }

  // Nothing left for the crew to start.
  bool crewed() const {
    for (std::size_t i = 0; i < scene_->engineCount(); ++i)
      if (const Telemetry t = scene_->telemetry(i); t.phase != Phase::Running && !t.automatic) return false;
    return true;
  }

  // The engines a switch works on.
  std::vector<std::size_t> reach(int engine) const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < scene_->engineCount(); ++i)
      if (engine == kTogether ? scene_->telemetry(i).phase != Phase::Running : static_cast<int>(i) == engine) out.push_back(i);
    if (out.empty() && engine == kTogether)
      for (std::size_t i = 0; i < scene_->engineCount(); ++i) out.push_back(i);
    return out;
  }

  // Started together, no two engines go quite the same way. The one that speaks for all,
  // on the dials and through the coach, is one in trouble, or else the one furthest behind.
  std::size_t speaker(int engine) const {
    if (engine != kTogether) return std::min(static_cast<std::size_t>(engine), scene_->engineCount() - 1);  // the next aircraft may have more of them
    static constexpr std::array kOrder = {Advice::Hot, Advice::Coasting, Advice::None, Advice::Rest, Advice::Purge, Advice::Wait, Advice::FuelNow, Advice::StarterNow, Advice::Lighting, Advice::Climbing};
    const auto progress = [this](std::size_t i) {
      const Telemetry t = scene_->telemetry(i);
      if (t.phase == Phase::Running) return kOrder.size() + 1;
      if (coach(t, aircraft_.start).tone == Advised::Alarm) return std::size_t{0};
      return static_cast<std::size_t>(std::find(kOrder.begin(), kOrder.end(), t.advice) - kOrder.begin()) + 1;
    };
    std::size_t last = 0;
    for (std::size_t i = 1; i < scene_->engineCount(); ++i)
      if (progress(i) < progress(last)) last = i;
    return last;
  }

  // Whether a switch is on. Where engines differ, it stands as on the one that waits for it,
  // or else it is on if it is on anywhere.
  bool shows(char control, int engine) const {
    const auto on = [&](std::size_t i) { const Telemetry t = scene_->telemetry(i); return control == 's' ? t.starter : t.fuel; };
    const std::size_t i = speaker(engine);
    if (engine != kTogether || coach(scene_->telemetry(i), aircraft_.start).key == (control == 's' ? ' ' : 'f')) return on(i);
    const auto engines = reach(engine);
    return std::any_of(engines.begin(), engines.end(), on);
  }

  void change(Engines engines) {
    pending_ = engines;
    leverThen_ = lever_, specialThen_ = special_, mutedThen_ = muted_;
  }

  void build() {
    const Engines engines = *std::exchange(pending_, std::nullopt);
    built_ = index_;
    aircraft_ = all()[index_];
    aircraft_.mounts.resize(this->engines());
    SceneOptions o;
    o.view = view_;
    o.seed = seed_;
    auto scene = std::make_unique<Scene>(aircraft_, o);
    for (std::size_t k = 0; k < muted_.size(); ++k) scene->setStemGain(static_cast<Stem>(k), mutedThen_[k] ? 0.0 : 1.0);
    scene->setSpecial(specialThen_);
    if (engines == Engines::Running) scene->settle(leverThen_);
    else scene->setThrottle(leverThen_);
    if (engines == Engines::AsTheyAre) scene->adopt(*scene_);
    const std::size_t known = 3 * index_ + static_cast<std::size_t>(view_);
    const bool brought = seed_ == 1 && most_ == kNoLimit && known < references_.size() && references_[known] > 0.0;
    output_ = std::make_unique<Output>(brought ? references_[known] : referenceLevel(aircraft_, o), view_ == View::Flyby ? Output::kPassRatio : kRatio);
    scene_ = std::move(scene);
    left_ = 0;  // nothing more from the old one
    distance_ = scene_->distance(), leaving_ = false;
    if (engines == Engines::AsTheyAre) return;
    if (lever_ != leverThen_) scene_->setThrottle(lever_);
    if (special_ != specialThen_) scene_->setSpecial(special_);
    for (std::size_t k = 0; k < muted_.size(); ++k)
      if (muted_[k] != mutedThen_[k]) scene_->setStemGain(static_cast<Stem>(k), muted_[k] ? 0.0 : 1.0);
    for (const auto& [control, engine] : std::exchange(waiting_, {})) act(control, engine);
  }

  StereoFrame next() {
    if (left_ == 0) {
      left_ = kBlock;
      scene_->render(block_);
      output_->process(block_);
    }
    StereoFrame f = block_[kBlock - left_--];
    fade_ = std::clamp(fade_ + (pending_ ? -1.0 : 1.0) / (0.08 * kSampleRate), 0.0, 1.0);
    f.left *= fade_, f.right *= fade_;
    history_[historyHead_] = 0.5 * (f.left + f.right);
    historyHead_ = (historyHead_ + 1) % kHistory;
    return f;
  }

  Aircraft aircraft_;
  std::unique_ptr<Scene> scene_;
  std::unique_ptr<Output> output_;
  std::optional<Engines> pending_;
  std::vector<std::pair<char, int>> waiting_;
  std::vector<double> references_;

  std::size_t index_ = 0, built_ = 0;  // the aircraft wanted, and the one you hear
  int selected_ = kTogether;
  std::size_t most_ = kNoLimit;
  View view_ = View::Ramp;
  double lever_ = 0.0, before_ = 0.0;  // now, and before the fly-by
  bool raised_ = false;  // for the fly-by, by nobody's hand
  bool asks_ = false;    // for a fly-by, with engines that do not run
  bool special_ = false;
  std::array<bool, kStemCount> muted_{};
  double leverThen_ = 0.0;  // these three as they were when the change was asked for
  bool specialThen_ = false;
  std::array<bool, kStemCount> mutedThen_{};
  std::uint64_t seed_ = 1;

  std::array<StereoFrame, kBlock> block_{};
  std::size_t left_ = 0;  // of the block, not yet handed out
  double fade_ = 0.0;
  std::array<double, kHistory> history_{};
  std::size_t historyHead_ = 0;
  std::vector<double> heard_;
  std::array<float, kBands> bands_{};

  double step_ = 1.0, at_ = 0.0;  // samples of ours for each of the device's, and how far between two we are
  Between near_;
  std::vector<float> out_;

  double distance_ = 0.0;
  bool leaving_ = false;
  std::string text_;
};

const char* Cockpit::state() {
  const std::size_t count = scene_->engineCount(), running = runningEngines();
  const std::size_t spoken = speaker(selected_);
  const Telemetry gauges = scene_->telemetry(spoken);
  const Advised advised = coach(gauges, aircraft_.start);

  // With one engine at a time, another may want a hand and has no other way to say so.
  std::size_t needy = count;
  bool trouble = false;
  for (std::size_t step = 1; step < count && !trouble && selected_ != kTogether; ++step) {  // in the order in which n reaches them
    const std::size_t i = (spoken + step) % count;
    const Telemetry t = scene_->telemetry(i);
    const Advised says = coach(t, aircraft_.start);
    if (says.key == 0 || t.advice == Advice::Rest) continue;
    trouble = says.tone == Advised::Alarm;
    if (needy == count || trouble) needy = i;
  }

  // Where a fly-by is on its way past: -1 coming in, 0 overhead, 1 gone.
  const double distance = scene_->distance();
  if (distance != distance_) leaving_ = distance > distance_, distance_ = distance;
  const double closest = std::hypot(aircraft_.flybyHeight, aircraft_.flybyOffset);
  const double span = std::max(13.0 * aircraft_.flybySpeed, 7.0 * aircraft_.flybyHeight);
  const double along = std::min(1.0, std::sqrt(std::max(0.0, square(distance) - square(closest))) / span);

  Json j;
  j.open('{').pair("aircraft", built_).pair("view", viewName(view_)).pair("lever", lever_).pair("special", special_).pair("selected", selected_).pair("seed", static_cast<double>(seed_));
  j.pair("fitted", all()[built_].mounts.size()).pair("count", count).pair("running", running).pair("distance", distance).pair("along", leaving_ ? along : -along).pair("busy", pending_.has_value()).pair("raised", raised_).pair("asks", asks_ && !allRun());
  j.key("muted").open('[');
  for (bool m : muted_) j.put(m);
  j.close(']').key("engines").open('[');
  for (std::size_t i = 0; i < count; ++i) {
    const Telemetry t = scene_->telemetry(i);
    j.open('{').pair("phase", static_cast<int>(t.phase)).pair("alarm", coach(t, aircraft_.start).tone == Advised::Alarm).close('}');
  }
  j.close(']').pair("phase", static_cast<int>(gauges.phase)).pair("starter", shows('s', selected_)).pair("fuel", shows('f', selected_)).pair("crew", gauges.automatic).pair("crewed", crewed());

  std::string say = forButtons(gauges, aircraft_.start);
  const bool started = gauges.phase == Phase::Running;
  const auto add = [&say](const std::string& more) { say += (say.ends_with('.') || say.ends_with('!') ? " " : ". ") + more; };
  if (selected_ != kTogether && started && running < count) add("On to the next engine.");
  if (lever_ > 0.0 && !started && gauges.advice != Advice::Flooded) add("Lever to idle first.");
  j.pair("say", say).pair("tone", static_cast<int>(advised.tone)).pair("key", std::string(advised.key ? 1 : 0, advised.key));
  if (needy < count) j.pair("needy", needy).pair("trouble", trouble).pair("needySays", engineName(aircraft_, needy) + (trouble ? " in trouble" : " is waiting"));
  j.pair("burning", gauges.fuel && (gauges.advice == Advice::Climbing || gauges.advice == Advice::Hot || gauges.advice == Advice::Hung || gauges.advice == Advice::StarterOut || started));

  double turns = 0.0;  // of what the page draws, per second
  j.key("gauges").open('[');
  for (int i = 0; i < gauges.gaugeCount; ++i) {
    const Gauge& g = gauges.gauges[static_cast<std::size_t>(i)];
    const std::string label = g.label, unit = g.unit;
    // Of the shafts it is the first on the list that carries the fan, except where a propeller has its own dial.
    if (i == 0) turns = unit == "%" ? g.value / 100.0 * ratedRpm(aircraft_) / 60.0 : (unit == "Hz" ? g.value : g.value / 60.0);
    if (label == "PROP" || label == "ROTOR") turns = g.value / 60.0;
    j.open('{').pair("label", label).pair("unit", unit).pair("value", g.value).pair("fraction", clamp01(g.fraction)).pair("mark", g.mark).pair("limit", unit == "C").close('}');
  }
  j.close(']').pair("turns", turns).close('}');
  text_ = j.text();
  return text_.c_str();
}

std::string describeAll() {
  Json j;
  j.open('[');
  for (const Aircraft& a : catalog()) {
    const Face& face = faceOf(a);
    j.open('{').pair("id", a.id).pair("name", a.name).pair("engine", a.engine).pair("family", a.family).pair("description", a.description).pair("special", a.special);
    j.pair("specialDoes", a.hasReheat() ? "Near full power" : (a.special.empty() ? "" : "Cuts the sparks while it is on"));
    j.pair("mark", face.mark).pair("kind", face.kind).pair("blades", face.blades).pair("vanes", face.vanes).pair("clockwise", face.clockwise);
    j.key("engines").open('[');
    for (std::size_t i = 0; i < a.mounts.size(); ++i) j.put(engineName(a, i));
    j.close(']').key("mounts").open('[');
    for (const Vec3& m : a.mounts) j.open('[').put(m.x).put(m.y).close(']');
    j.close(']').key("facts").open('[');
    for (const Fact& f : a.facts) j.open('[').put(f.label).put(f.value).close(']');
    j.close(']').pair("rampDistance", a.rampDistance).pair("rampBearing", a.rampBearing).pair("height", a.flybyHeight).pair("speed", a.flybySpeed).pair("cockpitX", a.cockpit.x);
    j.pair("starter", a.start.starter).pair("fuel", a.start.fuel).pair("lamp", a.start.lamp).pair("note", a.start.note + (a.start.inReality.empty() ? "" : " " + a.start.inReality)).pair("fuelFirst", a.start.fuelFirst);
    j.close('}');
  }
  return j.close(']').text();
}

Cockpit& cockpit() {
  static Cockpit one;
  return one;
}

View viewAt(int i) { return i == 1 ? View::Flyby : (i == 2 ? View::Cockpit : View::Ramp); }  // in the order of the enum

}  // namespace
}  // namespace aero

using aero::cockpit;

WEB(describe) const char* describe() {
  static const std::string text = aero::describeAll();
  return text.c_str();
}
WEB(reference) double reference(int aircraft, int view) { return cockpit().reference(static_cast<std::size_t>(aircraft), aero::viewAt(view)); }
WEB(know) void know(int aircraft, int view, double pascals) { cockpit().setReference(static_cast<std::size_t>(aircraft), static_cast<std::size_t>(view), pascals); }
WEB(begin) void begin(int aircraft, int running) { cockpit().open(static_cast<std::size_t>(aircraft), running != 0); }

WEB(rate) void rate(double deviceRate) { cockpit().setRate(deviceRate); }
WEB(hurry) void hurry() { cockpit().hurry(); }

WEB(lever) void lever(double t) { cockpit().setLever(t); }
WEB(special) void special(int on) { cockpit().setSpecial(on != 0); }
WEB(mute) void mute(int stem, int on) { cockpit().setMute(static_cast<std::size_t>(stem), on != 0); }
WEB(select_engine) void select_engine(int engine) { cockpit().select(engine); }  // -1: all of them together
WEB(starter) void starter(int engine) { cockpit().act('s', engine); }
WEB(fuel) void fuel(int engine) { cockpit().act('f', engine); }
WEB(crew) void crew() { cockpit().act('a', 0); }
WEB(aircraft) void aircraft(int index) { cockpit().setAircraft(static_cast<std::size_t>(index)); }
WEB(view) void view(int which) { cockpit().setView(aero::viewAt(which)); }
WEB(fly) void fly() { cockpit().fly(); }
WEB(restart) void restart(int running) { cockpit().restart(running != 0); }
WEB(seed) void seed(double number) { cockpit().setSeed(static_cast<std::uint64_t>(number)); }
WEB(most) void most(int engines) { cockpit().setMost(static_cast<std::size_t>(engines)); }

WEB(building) int building() { return cockpit().aboutToBuild(); }
WEB(render) const float* render(int frames) { return cockpit().render(static_cast<std::size_t>(frames)); }
WEB(state) const char* state() { return cockpit().state(); }
WEB(spectrum) const float* spectrum() { return cockpit().spectrum(); }
WEB(bands) int bands() { return static_cast<int>(aero::Cockpit::kBands); }
