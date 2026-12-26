// aerophone: aircraft engine sounds, computed from the engine.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

#include "cockpit.hpp"
#include "scenario.hpp"
#include "spectrum.hpp"

namespace {

using namespace aero;

struct UsageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

void printHelp() {
  std::puts(
      "aerophone - aircraft engine sounds, computed from the engine\n"
      "\n"
      "  aerophone play [aircraft] [--view V] [--running]     fly it live from the keyboard\n"
      "  aerophone render <aircraft> [options]                write a WAV file\n"
      "  aerophone demo [--out DIR] [--scenario S]            render every aircraft\n"
      "  aerophone list                                       what is in the hangar\n"
      "  aerophone info <aircraft>                            the numbers behind one engine\n"
      "  aerophone analyze <file.wav>                         spectrum of any WAV file\n"
      "\n"
      "render options\n"
      "  --scenario S      (default tour)");
  for (Scenario s : kScenarios) std::printf("                      %-9s %s\n", scenarioName(s), scenarioDescription(s));
  std::puts(
      "  --out FILE        output file (default <aircraft>-<scenario>.wav)\n"
      "  --view V          ramp, cockpit or flyby (default ramp)\n"
      "  --throttle X      lever position 0..1\n"
      "  --seconds N       override the length\n"
      "  --distance M      metres to the aircraft; for a fly-by, its height\n"
      "  --bearing D       ramp view: degrees off the nose, 0 = dead ahead, 180 = behind\n"
      "  --speed V         fly-by speed in m/s\n"
      "  --solo STEM       propeller, exhaust, inlet, jet or mechanical only\n"
      "  --seed N          a different engine off the same production line\n"
      "\n"
      "play takes --view, --distance, --bearing, --speed and --seed as well.");
}

double parseNumber(const std::string& name, const std::string& text, double lo, double hi) {
  double value = 0.0;
  std::size_t used = 0;
  try {
    value = std::stod(text, &used);
  } catch (const std::exception&) {
    used = 0;
  }
  if (used == 0 || used != text.size() || !(value >= lo && value <= hi)) {
    char range[96];
    std::snprintf(range, sizeof range, " must be a number from %g to %g", lo, hi);
    throw UsageError(name + range + ", not \"" + text + "\"");
  }
  return value;
}

struct Arguments {
  std::vector<std::string> positional;
  std::map<std::string, std::string> options;

  Arguments(int argc, char** argv, const std::set<std::string>& valued, const std::set<std::string>& flags) {
    for (int i = 2; i < argc; ++i) {
      const std::string arg = argv[i];
      if (arg.rfind("--", 0) != 0) {
        positional.push_back(arg);
      } else if (flags.count(arg)) {
        options[arg] = "";
      } else if (valued.count(arg)) {
        if (++i >= argc) throw UsageError(arg + " needs a value");
        options[arg] = argv[i];
      } else {
        throw UsageError("unknown option " + arg);
      }
    }
  }
  bool has(const std::string& key) const { return options.count(key) > 0; }
  std::string text(const std::string& key, const std::string& fallback) const {
    const auto it = options.find(key);
    return it == options.end() ? fallback : it->second;
  }
  double number(const std::string& key, double fallback, double lo, double hi) const {
    const auto it = options.find(key);
    return it == options.end() ? fallback : parseNumber(key, it->second, lo, hi);
  }
};

const Aircraft& requireAircraft(const std::string& id) {
  std::string lower = id;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (const Aircraft* a = findAircraft(lower)) return *a;
  std::string known;
  for (const Aircraft& a : catalog()) known += " " + a.id;
  throw UsageError("no single aircraft matches \"" + id + "\"; choose from:" + known);
}

SceneOptions sceneOptions(const Arguments& args) {
  SceneOptions o;
  const std::string view = args.text("--view", "ramp");
  const auto parsed = parseView(view);
  if (!parsed) throw UsageError("unknown view \"" + view + "\"; choose ramp, flyby or cockpit");
  o.view = *parsed;
  o.distance = args.number("--distance", 0.0, 3.0, 3000.0);
  o.bearing = args.number("--bearing", -1.0, 0.0, 180.0);
  o.speed = args.number("--speed", 0.0, 20.0, 260.0);
  o.seed = static_cast<std::uint64_t>(args.number("--seed", 1.0, 0.0, 1e9));
  return o;
}

void list() {
  std::set<std::string> done;
  for (const Aircraft& first : catalog()) {
    if (!done.insert(first.family).second) continue;
    std::printf("%s%s\n", done.size() > 1 ? "\n" : "", first.family.c_str());
    for (const Aircraft& a : catalog())
      if (a.family == first.family) std::printf("  %-11s %-34s %s%s\n", a.id.c_str(), a.name.c_str(), a.mounts.size() > 1 ? (std::to_string(a.mounts.size()) + " x ").c_str() : "", a.engine.c_str());
  }
}

void info(const Aircraft& a) {
  std::printf("%s\n%s%s\n\n%s\n\n", a.name.c_str(), a.mounts.size() > 1 ? (std::to_string(a.mounts.size()) + " x ").c_str() : "", a.engine.c_str(), a.description.c_str());
  for (const Fact& f : a.facts) std::printf("  %-15s %s\n", f.label.c_str(), f.value.c_str());
  if (!a.special.empty()) std::printf("  %-15s %s\n", "Extra control", a.special.c_str());
  std::printf("  %-15s about %.0f s\n", "Start to idle", a.startSeconds);
  const std::string starter = "  space  " + a.start.starter, fuel = "  f      " + a.start.fuel;
  const std::string pause = a.start.waitFor.empty() ? "" : "         wait for " + a.start.waitFor + "\n";
  std::printf("\nStarting it by hand (aerophone play %s)\n%s\n%s%s\n  %s\n", a.id.c_str(), (a.start.fuelFirst ? fuel : starter).c_str(), pause.c_str(), (a.start.fuelFirst ? starter : fuel).c_str(), a.start.note.c_str());
  if (!a.start.inReality.empty()) std::printf("  %s\n", a.start.inReality.c_str());
}

// Better to find out before the work than after it.
void requireWritable(const std::filesystem::path& path) {
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
  const bool existed = std::filesystem::exists(path);
  const bool opened = std::ofstream(path, std::ios::app).is_open();
  if (!opened) throw std::runtime_error("cannot write " + path.string());
  if (!existed) std::filesystem::remove(path);
}

void render(const Aircraft& a, const Performance& p, const std::string& path) {
  requireWritable(path);
  const auto begun = std::chrono::steady_clock::now();
  const auto audio = perform(a, p);
  writeWav(path, audio);
  double peak = 0.0;
  for (const StereoFrame& f : audio) peak = std::max({peak, std::abs(f.left), std::abs(f.right)});
  if (peak < 1e-4) std::fprintf(stderr, "note: %s: no %ssound in this recording; the file is silent\n", a.name.c_str(), p.solo ? (std::string(kStemNames[static_cast<std::size_t>(*p.solo)]) + " ").c_str() : "");
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count();
  const double length = static_cast<double>(audio.size()) * kDt;
  std::printf("%-44s %6.1f s of audio, %.0fx real time\n", path.c_str(), length, length / std::max(1e-3, took));
  std::fflush(stdout);
}

Performance performance(const Arguments& args) {
  Performance p;
  const std::string scenario = args.text("--scenario", "tour");
  const auto parsed = parseScenario(scenario);
  if (!parsed) throw UsageError("unknown scenario \"" + scenario + "\"");
  p.scenario = *parsed;
  p.scene = sceneOptions(args);
  if (args.has("--view")) {
    if (p.scene.view == View::Flyby && !args.has("--scenario")) p.scenario = Scenario::Flyby;
    if ((p.scene.view == View::Flyby) != (p.scenario == Scenario::Flyby)) throw UsageError(std::string("the ") + viewName(p.scene.view) + " view and the " + scenarioName(p.scenario) + " scenario do not go together");
  }
  const bool flyby = p.scenario == Scenario::Flyby;
  const auto ignore = [&](const char* option, bool ignored) {
    if (args.has(option) && ignored) std::fprintf(stderr, "note: %s has no effect here\n", option);
  };
  ignore("--speed", !flyby);
  ignore("--bearing", flyby || p.scene.view == View::Cockpit);
  ignore("--distance", p.scene.view == View::Cockpit);
  ignore("--throttle", p.scenario == Scenario::Start || p.scenario == Scenario::Mistimed || p.scenario == Scenario::Shutdown);
  p.throttle = args.number("--throttle", -1.0, 0.0, 1.0);
  p.seconds = args.number("--seconds", 0.0, 0.1, 1800.0);
  if (args.has("--solo")) {
    for (int k = 0; k < kStemCount; ++k)
      if (args.text("--solo", "") == kStemNames[static_cast<std::size_t>(k)]) p.solo = static_cast<Stem>(k);
    if (!p.solo) throw UsageError("--solo takes propeller, exhaust, inlet, jet or mechanical");
  }
  return p;
}

void analyzeFile(const std::string& path) {
  double rate = 0.0;
  const std::vector<double> audio = readWavMono(path, rate);
  if (audio.size() < 1024) throw std::runtime_error(path + " is too short to analyse");
  Spectrum s = analyze(audio, 32768);
  s.binHz *= rate / kSampleRate;  // the file has its own clock
  const SignalStats stats = measure(audio);
  std::printf("%s: %.2f s at %.0f Hz\n  crest %.1f dB, skewness %.2f, kurtosis %.1f\n\n", path.c_str(), static_cast<double>(audio.size()) / rate, rate, stats.crestDb, stats.skewness, stats.kurtosis);
  const double total = s.totalPower() + 1e-30;
  for (int i = 0; i < kOctaves; ++i) {
    const double c = octaveCentre(i);
    const double db = 10.0 * std::log10(s.bandPower(c / std::sqrt(2.0), c * std::sqrt(2.0)) / total + 1e-9);
    std::printf("  %6.0f Hz %6.1f dB  %s\n", c, db, std::string(static_cast<std::size_t>(std::max(0.0, db + 60.0) * 0.8), '#').c_str());
  }
  std::puts("\n  strongest lines");
  Spectrum rest = s;
  for (int i = 0; i < 8; ++i) {
    const double hz = rest.peakHz(15.0, 12000.0);
    if (hz <= 0.0) break;
    std::printf("  %8.1f Hz  %6.1f dB\n", hz, 10.0 * std::log10(s.bandPower(hz - 2.5 * s.binHz, hz + 2.5 * s.binHz) / total + 1e-12));
    for (std::size_t b = 0; b < rest.power.size(); ++b)
      if (std::abs(static_cast<double>(b) * s.binHz - hz) < std::max(4.0 * s.binHz, 0.02 * hz)) rest.power[b] = 0.0;
  }
}

int run(int argc, char** argv) {
  const std::string command = argc > 1 ? argv[1] : "help";
  const std::set<std::string> sceneArgs = {"--view", "--distance", "--bearing", "--speed", "--seed"};
  std::set<std::string> renderArgs = sceneArgs;
  renderArgs.insert({"--scenario", "--out", "--throttle", "--seconds", "--solo"});

  const bool asked = std::any_of(argv + std::min(argc, 1), argv + argc, [](const char* a) { return std::string_view(a) == "--help" || std::string_view(a) == "-h"; });
  if (command == "help" || asked) {
    printHelp();
  } else if (command == "list") {
    list();
  } else if (command == "info") {
    const Arguments args(argc, argv, {}, {});
    if (args.positional.size() != 1) throw UsageError("info takes one aircraft");
    info(requireAircraft(args.positional[0]));
  } else if (command == "play") {
    const Arguments args(argc, argv, sceneArgs, {"--running"});
    if (args.positional.size() > 1) throw UsageError("play takes one aircraft");
    const Aircraft& a = args.positional.empty() ? catalog().front() : requireAircraft(args.positional[0]);
    const SceneOptions options = sceneOptions(args);
    try {
      runCockpit(a, options, args.has("--running"));
    } catch (const std::runtime_error& e) {
      throw std::runtime_error(e.what() + std::string("\n(aerophone render ") + a.id + " needs neither sound card nor terminal: it writes a WAV file)");
    }
  } else if (command == "render") {
    const Arguments args(argc, argv, renderArgs, {});
    if (args.positional.size() != 1) throw UsageError("render takes one aircraft");
    const Aircraft& a = requireAircraft(args.positional[0]);
    const Performance p = performance(args);
    render(a, p, args.text("--out", a.id + "-" + scenarioName(p.scenario) + ".wav"));
  } else if (command == "demo") {
    const Arguments args(argc, argv, renderArgs, {});
    if (!args.positional.empty()) throw UsageError("demo renders every aircraft; use render for one");
    const Performance p = performance(args);
    const std::filesystem::path folder = args.text("--out", "demo");
    std::filesystem::create_directories(folder);
    for (const Aircraft& a : catalog()) render(a, p, (folder / (a.id + "-" + scenarioName(p.scenario) + ".wav")).string());
  } else if (command == "analyze") {
    const Arguments args(argc, argv, {}, {});
    if (args.positional.size() != 1) throw UsageError("analyze takes one WAV file");
    analyzeFile(args.positional[0]);
  } else {
    throw UsageError("unknown command \"" + command + "\"");
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const UsageError& e) {
    std::fprintf(stderr, "aerophone: %s\n(aerophone help shows usage)\n", e.what());
    return 2;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "aerophone: %s\n", e.what());
    return 1;
  }
}
