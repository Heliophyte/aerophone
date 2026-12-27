#include "cockpit.hpp"

#include <chrono>
#include <cstdio>
#include <mutex>
#include <string_view>
#include <thread>

#include "audio_device.hpp"
#include "coach.hpp"
#include "spectrum.hpp"
#include "terminal.hpp"

namespace aero {
namespace {

// Shares one Scene between the audio thread and the keyboard thread.
class Player {
 public:
  // Swaps in a new scene; the old one fades out first so nothing clicks.
  // With `keep`, the engines move over from the old scene as they are.
  void load(std::unique_ptr<Scene> scene, View view, double reference, bool keep) {
    std::unique_lock lock(mutex_);
    keep_ = keep && scene_ && (!next_ || keep_);
    next_ = std::move(scene);
    nextOutput_ = std::make_unique<Output>(reference, Output::ratioFor(view));
  }

  template <class Action>
  void with(Action action) {
    const std::lock_guard lock(mutex_);
    if (Scene* s = next_ && !keep_ ? next_.get() : scene_.get()) action(*s);
  }

  std::vector<double> recent() {
    const std::lock_guard lock(mutex_);
    std::vector<double> out(kHistory);
    for (std::size_t i = 0; i < kHistory; ++i) out[i] = history_[(historyHead_ + i) % kHistory];
    return out;
  }

  void fill(std::span<StereoFrame> out) {
    const std::lock_guard lock(mutex_);
    if (next_ && (!scene_ || fade_ <= 0.0)) {
      if (keep_) next_->adopt(*scene_);
      keep_ = false;
      scene_ = std::move(next_);
      output_ = std::move(nextOutput_);
    }
    if (scene_) {
      scene_->render(out);
      output_->process(out);
    } else {
      std::fill(out.begin(), out.end(), StereoFrame{});
    }
    for (StereoFrame& f : out) {
      fade_ = std::clamp(fade_ + (next_ ? -1.0 : 1.0) / (0.08 * kSampleRate), 0.0, 1.0);
      f.left *= fade_;
      f.right *= fade_;
      history_[historyHead_] = 0.5 * (f.left + f.right);
      historyHead_ = (historyHead_ + 1) % kHistory;
    }
  }

 private:
  static constexpr std::size_t kHistory = 4096;
  std::mutex mutex_;
  std::unique_ptr<Scene> scene_, next_;
  std::unique_ptr<Output> output_, nextOutput_;
  bool keep_ = false;
  double fade_ = 0.0;
  std::array<double, kHistory> history_{};
  std::size_t historyHead_ = 0;
};

// `mark` draws a line across the dial, 0 = none: red for a limit, else yellow.
std::string bar(double fraction, int width, double mark = 0.0, bool limit = false) {
  static const std::array<const char*, 8> eighths = {"", "▏", "▎", "▍", "▌", "▋", "▊", "▉"};
  const int units = static_cast<int>(std::lround(clamp01(fraction) * width * 8));
  const int line = mark > 0.0 ? std::clamp(static_cast<int>(mark * width), 0, width - 1) : -1;
  std::string out;
  for (int i = 0; i < width; ++i) {
    if (i == line) out += limit ? "\x1b[1;31m┃\x1b[0m" : "\x1b[1;33m┃\x1b[0m";
    else if (i < units / 8) out += "█";
    else if (i == units / 8 && units % 8) out += eighths[static_cast<std::size_t>(units % 8)];
    else out += "·";
  }
  return out;
}

std::string format(const char* pattern, auto... values) {
  std::array<char, 256> buffer;
  std::snprintf(buffer.data(), buffer.size(), pattern, values...);
  return buffer.data();
}

// The whole display has to fit a window of 80 columns and 24 rows. In a narrower
// one, whatever tells the pilot what to do breaks into more lines.
std::string wrapped(const std::string& text) {
  const std::size_t width = static_cast<std::size_t>(std::clamp(Terminal::columns() - 1, 20, 79));
  std::string out = " ";
  std::size_t column = 1;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find(' ', at), text.size());
    if (column + 1 + end - at > width) out += "\n ", column = 1;
    out += " " + text.substr(at, end - at);
    column += 1 + end - at;
    at = end + 1;
  }
  return out;
}

// Third-octave display, 25 Hz to 12.5 kHz, falling back slowly like a meter.
class SpectrumDisplay {
 public:
  std::string draw(const std::vector<double>& audio, int rows) {
    static const std::array<const char*, 9> blocks = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    const Spectrum s = analyze(audio, 4096);
    for (std::size_t i = 0; i < kBands; ++i) {
      const double centre = 25.0 * std::pow(2.0, static_cast<double>(i) / 3.0);
      const double low = std::min(centre / 1.1225, centre - 0.6 * s.binHz);
      const double high = std::max(centre * 1.1225, centre + 0.6 * s.binHz);
      const double db = 10.0 * std::log10(s.bandPower(low, high) + 1e-12);
      levels_[i] = std::max(clamp01((db + 68.0) / 60.0), levels_[i] - 0.05);
    }
    std::string out;
    for (int row = rows - 1; row >= 0; --row) {
      out += "  ";
      for (double level : levels_) {
        const int fill = std::clamp(static_cast<int>(std::lround(level * rows * 8)) - row * 8, 0, 8);
        const char* cell = blocks[static_cast<std::size_t>(fill)];
        out += std::string(cell) + cell;
      }
      out += "\n";
    }
    return out + "  25    50    100   200   400   800   1.6k  3.2k  6.3k  12k Hz\n";
  }

 private:
  static constexpr std::size_t kBands = 28;
  std::array<double, kBands> levels_{};
};

const char* phaseName(Phase phase) {
  switch (phase) {
    case Phase::Off: return "OFF";
    case Phase::Starting: return "STARTING";
    case Phase::Running: return "RUNNING";
    case Phase::Stopping: return "STOPPING";
  }
  return "";
}

}  // namespace

void runCockpit(const Aircraft& first, const SceneOptions& options, bool running) {
  const auto& all = catalog();
  std::size_t index = static_cast<std::size_t>(std::find_if(all.begin(), all.end(), [&](const Aircraft& a) { return a.id == first.id; }) - all.begin());

  Player player;
  const auto device = AudioDevice::open([&player](std::span<StereoFrame> out) { player.fill(out); });
  Terminal terminal;
  SpectrumDisplay display;

  View view = options.view;
  double throttle = 0.0, throttleBefore = 0.0;  // now, and before the fly-by
  bool special = false;
  std::array<bool, kStemCount> muted{};
  std::size_t selected = 0;  // the engine that starter and fuel work on
  SwitchKey starterKey, fuelKey, specialKey;
  double crewCalled = -10.0, flybyMissed = -10.0;
  const auto seconds = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };

  enum class Engines { Cold, Running, AsTheyAre };
  const auto load = [&](Engines engines) {
    terminal.draw("\n  " + all[index].name + " ...\n");
    SceneOptions o = options;
    o.view = view;
    if (view != options.view) o.distance = 0.0;  // a ramp distance is no fly-by height
    auto scene = std::make_unique<Scene>(all[index], o);
    for (int k = 0; k < kStemCount; ++k) scene->setStemGain(static_cast<Stem>(k), muted[static_cast<std::size_t>(k)] ? 0.0 : 1.0);
    scene->setSpecial(special);
    if (engines == Engines::Running) scene->settle(throttle);
    else scene->setThrottle(throttle);
    player.load(std::move(scene), view, referenceLevel(all[index], o), engines == Engines::AsTheyAre);
  };
  if (view == View::Flyby) running = true, throttle = all[index].flybyThrottle;
  load(running ? Engines::Running : Engines::Cold);

  while (!Terminal::interrupted()) {
    const std::pair shown(index, selected);
    Telemetry gauges;
    double distance = 0.0;
    std::size_t runningEngines = 0;
    std::optional<std::size_t> needy;  // another engine that wants a hand, and has no other way to say so
    bool trouble = false;
    player.with([&](Scene& s) {
      gauges = s.telemetry(selected);
      distance = s.distance();
      const std::size_t count = s.engineCount();
      for (std::size_t i = 0; i < count; ++i) runningEngines += s.telemetry(i).phase == Phase::Running;
      for (std::size_t step = 1; step < count && !trouble; ++step) {  // in the order in which n reaches them
        const std::size_t i = (selected + step) % count;
        const Telemetry t = s.telemetry(i);
        const Advised says = coach(t, all[index].start);
        if (says.key == 0 || t.advice == Advice::Rest) continue;
        trouble = says.tone == Advised::Alarm;
        if (!needy || trouble) needy = i;
      }
    });

    const auto setThrottle = [&](double t) {
      throttle = clamp01(t);
      player.with([&](Scene& s) { s.setThrottle(throttle); });
    };
    const auto setSpecial = [&](bool on) {
      special = on && !all[index].special.empty();
      player.with([&](Scene& s) { s.setSpecial(special); });
    };
    const std::size_t engines = all[index].mounts.size();
    const bool allRun = runningEngines == engines;
    // Building a scene takes a moment. Held keys arrive faster than that, so only
    // the last aircraft of a burst gets built.
    std::optional<Engines> reload;
    const auto flush = [&] {
      if (reload) load(*reload);
      reload.reset();
    };
    for (int key = terminal.readKey(); key != static_cast<int>(Key::None) && !Terminal::interrupted(); key = terminal.readKey()) {
      if (key >= 'A' && key <= 'Z') key += 'a' - 'A';  // caps lock
      if (key == static_cast<int>(Key::Escape) || key == 'q') return;
      if (key == static_cast<int>(Key::Up) || key == 'w') setThrottle(throttle + 0.04);
      if (key == static_cast<int>(Key::Down) || key == 's') setThrottle(throttle - 0.04);
      if (key >= '0' && key <= '9') setThrottle(key == '0' ? 1.0 : (key - '1') / 9.0);
      if (key == ' ' && starterKey.flips(seconds())) {
        flush();
        player.with([&](Scene& s) { s.setStarter(selected, !s.telemetry(selected).starter); });
      }
      if (key == 'f' && fuelKey.flips(seconds())) {
        flush();
        player.with([&](Scene& s) { s.setFuel(selected, !s.telemetry(selected).fuel); });
      }
      // Held, this one counts once. Flipped to and fro like the switches, it would cut engines that run.
      if (key == 'a' && seconds() - std::exchange(crewCalled, seconds()) > 0.8) {
        flush();
        player.with([](Scene& s) {
          // Engines someone is starting by hand go to the crew.
          bool nothingLeft = true;
          for (std::size_t i = 0; i < s.engineCount(); ++i) nothingLeft = nothingLeft && (s.telemetry(i).phase == Phase::Running || s.telemetry(i).automatic);
          nothingLeft ? s.stop() : s.start();
        });
      }
      if (key == 'n' || key == '\t') selected = (selected + 1) % all[index].mounts.size();
      if (key == 'x' && specialKey.flips(seconds())) setSpecial(!special);
      if (key == static_cast<int>(Key::Right) || key == static_cast<int>(Key::Left)) {
        index = (index + (key == static_cast<int>(Key::Right) ? 1 : all.size() - 1)) % all.size();
        throttle = view == View::Flyby ? all[index].flybyThrottle : 0.0;
        throttleBefore = 0.0;
        special = false;
        selected = 0;
        reload = view == View::Flyby || runningEngines > 0 ? Engines::Running : Engines::Cold;
      }
      if (key == 'v') {
        // Nothing flies past on engines that stand still, and nobody starts them unasked.
        const bool flies = reload ? *reload == Engines::Running : allRun;
        if (view == View::Flyby) throttle = throttleBefore;  // the lever was raised for the pass only
        if (view == View::Cockpit && !flies) flybyMissed = seconds();
        view = view == View::Ramp ? View::Cockpit : (view == View::Cockpit && flies ? View::Flyby : View::Ramp);
        if (view == View::Flyby) {
          throttleBefore = throttle;
          if (throttle < 0.3) throttle = all[index].flybyThrottle;
        }
        reload = flies ? Engines::Running : reload.value_or(Engines::AsTheyAre);
      }
      static const std::string stemKeys = "peijm";  // propeller exhaust inlet jet mechanical
      if (const auto k = key < 128 ? stemKeys.find(static_cast<char>(key)) : std::string::npos; k != std::string::npos) {
        muted[k] = !muted[k];
        player.with([&](Scene& s) { s.setStemGain(static_cast<Stem>(k), muted[k] ? 0.0 : 1.0); });
      }
    }
    if (Terminal::interrupted()) break;
    flush();
    if (shown != std::pair(index, selected)) continue;  // these dials belong to another engine

    const Aircraft& a = all[index];
    const bool started = gauges.phase == Phase::Running;
    const auto lamp = [](bool on) { return on ? "\x1b[1;32mON \x1b[0m" : "off"; };
    static const std::array<const char*, 3> tones = {"", "\x1b[1;32m", "\x1b[1;31m"};
    std::string panel = format("  %-9s", phaseName(gauges.phase)) + "view: " + viewName(view);
    if (view != View::Cockpit) panel += format(", %.0f m", distance);
    if (!a.special.empty()) panel += "   " + a.special + (special ? ": \x1b[1mON\x1b[0m" : ": off");
    panel += "\n  " + (a.leftRight ? std::string(selected == 0 ? "LEFT ENGINE" : "RIGHT ENGINE") : engines > 1 ? format("ENGINE %zu of %zu", selected + 1, engines) : std::string("ENGINE"));
    panel += std::string("   starter ") + lamp(gauges.starter) + "   " + a.start.lamp + " " + lamp(gauges.fuel);
    if (engines > 1) panel += format("   %zu running", runningEngines);
    if (needy) panel += std::string("   ") + tones[trouble ? Advised::Alarm : Advised::Act] + "n: " + (a.leftRight ? std::string(*needy == 0 ? "left engine" : "right engine") : format("engine %zu", *needy + 1)) + (trouble ? " in trouble" : " is waiting") + "\x1b[0m";
    Advised advised = coach(gauges, a.start);
    if (seconds() - flybyMissed < 6.0 && !allRun && advised.tone != Advised::Alarm) advised.text = "Back on the ramp: a fly-by needs all engines running. a: the crew starts them.";
    panel += std::string("\n") + tones[advised.tone] + wrapped(advised.text + (engines > 1 && started && !allRun ? "  n: next engine." : "")) + "\x1b[0m";
    const int dial = std::clamp(Terminal::columns() - 24, 10, 40);
    panel += "\n  LEVER    " + bar(throttle, dial) + format(" %4.0f %%", throttle * 100.0) + (throttle > 0.0 && !started && Terminal::columns() > dial + 32 ? "  1: idle first\n" : "\n");
    for (int i = 0; i < gauges.gaugeCount; ++i) {
      const Gauge& g = gauges.gauges[static_cast<std::size_t>(i)];
      const bool limit = std::string_view(g.unit) == "C";  // what a mark on a thermometer means
      panel += format("  %-8s ", g.label) + bar(g.fraction, dial, g.mark, limit) + format(std::abs(g.value) < 100.0 ? " %6.1f %s\n" : " %6.0f %s\n", g.value, g.unit);
    }

    std::string keys = "\n  stems:";
    for (std::size_t k = 0; k < kStemNames.size(); ++k) {
      const std::string name = kStemNames[k];
      keys += muted[k] ? "  \x1b[2;9m" + name + "\x1b[0m" : "  [" + name.substr(0, 1) + "]" + name.substr(1);
    }
    keys += "\n\n" + wrapped("space starter   f " + a.start.lamp + "   a crew starts/stops all" + (engines > 1 ? "   n next engine" : "") + "   q quit");
    keys += "\n" + wrapped("up/down lever, 1 idle..0 full   left/right aircraft   v view" + (a.special.empty() ? "" : "   x " + a.special));

    // Until the engine runs, a note on how to start it takes the place of the
    // description. In a low window the spectrum shrinks first, then this goes.
    const std::string description = wrapped(started ? a.description : a.start.note + (a.start.inReality.empty() ? "" : " " + a.start.inReality)) + "\n";
    const auto lines = [](const std::string& text) { return static_cast<int>(std::count(text.begin(), text.end(), '\n')); };
    const int others = 5 + lines(panel) + lines(keys);
    const bool described = Terminal::rows() >= others + lines(description) + 2;
    const int spectrum = std::clamp(Terminal::rows() - others - (described ? lines(description) : 0), 1, 6);
    std::string screen = "  \x1b[1m" + a.name + "\x1b[0m\n  " + a.engine + (engines > 1 ? format("  x%zu", engines) : "") + "\n";
    if (described) screen += "\x1b[2m" + description + "\x1b[0m";
    screen += panel + "\n" + display.draw(player.recent(), spectrum) + keys;
    terminal.draw(screen);
    std::this_thread::sleep_for(std::chrono::milliseconds(45));
  }
}

}  // namespace aero
