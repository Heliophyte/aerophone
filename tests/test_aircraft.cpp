// One aircraft through its whole repertoire. Usage: test_aircraft <id> [starts]
// With "starts" it is started by hand instead, well and badly.
//
// These are properties a listener or a pilot would notice at once if they
// broke: the dials read what the manuals say, the notes sit where the blades,
// cylinders and gears put them, the levers do something, nothing clicks, and it
// starts and stops.
#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <numeric>
#include <set>

#include "check.hpp"
#include "coach.hpp"
#include "scenario.hpp"
#include "spectrum.hpp"

using namespace aero;

namespace {

// --------------------------------------------------------- what it should do

// A dial reading, from docs/ENGINES.md. Speeds of a fixed-pitch propeller are
// quoted in flight; on the ground it is held back.
struct Dial {
  double lever, airspeed;
  const char* gauge;
  double value, tolerance;
};

const std::multimap<std::string, Dial>& dials() {
  static const std::multimap<std::string, Dial> table = {
      {"cessna172", {0, 0, "RPM", 675, 75}},
      {"cessna172", {1, 60, "RPM", 2700, 27}},
      {"rotax912", {0, 0, "RPM", 1600, 200}},
      {"rotax912", {1, 55, "RPM", 5800, 58}},
      {"rotax912", {1, 55, "PROP", 5800 * 21.0 / 51, 24}},
      {"sr22", {0, 0, "RPM", 650, 50}},
      {"sr22", {1, 0, "RPM", 2700, 27}},
      {"beaver", {0, 0, "RPM", 550, 60}},
      {"beaver", {1, 0, "RPM", 2300, 23}},
      {"corsair", {0, 0, "RPM", 750, 60}},
      {"corsair", {1, 0, "PROP", 1350, 14}},
      {"corsair", {1, 0, "MAP", 54, 2}},
      {"cessna172", {1, 0, "EGT", 700, 40}},
      {"sr22", {1, 0, "EGT", 710, 40}},
      {"rotax912", {1, 0, "EGT", 800, 30}},
      {"spitfire", {0, 0, "RPM", 675, 50}},
      {"spitfire", {1, 0, "RPM", 3000, 30}},
      {"spitfire", {1, 0, "PROP", 3000 * 21.0 / 44, 15}},
      {"spitfire", {1, 0, "MAP", 66.6, 4}},  // +18 lb boost
      {"mustang", {0, 0, "RPM", 675, 50}},
      {"mustang", {1, 0, "PROP", 3000 * 23.0 / 48, 15}},
      {"mustang", {1, 0, "MAP", 61, 3}},
      {"nieuport28", {0, 0, "RPM", 600, 100}},
      {"nieuport28", {1, 55, "RPM", 1350, 14}},
      {"b737", {0, 0, "N1", 20, 1}},
      {"b737", {0, 0, "N2", 60, 2}},
      {"b757", {0, 0, "N1", 21.5, 1}},
      {"b757", {0, 0, "N3", 56, 1}},
      {"b757", {1, 0, "N1", 95, 1}},
      {"b777", {0, 0, "N1", 21, 1}},
      {"b777", {0, 0, "N2", 66, 1}},
      {"b777", {1, 0, "N1", 100, 1}},
      {"b777x", {0, 0, "N1", 20, 1}},
      {"a380", {0, 0, "N1", 20.5, 1}},
      {"a380", {0, 0, "N2", 50, 1}},
      {"a350", {0, 0, "N1", 20, 1}},
      {"b747", {0, 0, "N1", 22.5, 1}},
      {"b747", {1, 0, "N1", 107, 1}},
      {"b787", {0, 0, "N1", 21.3, 1}},
      {"b787", {1, 0, "N1", 95, 1}},
      {"b727", {1, 0, "N1", 100, 1}},
      {"concorde", {0, 0, "N2", 66, 2}},
      {"f104", {0, 0, "RPM", 67, 1}},
      {"f104", {1, 0, "EGT", 590, 10}},
      {"f16", {0, 0, "N2", 70, 1}},
      {"pc12", {0, 0, "NG", 65, 1}},
      {"pc12", {0.5, 0, "PROP", 1700, 17}},
      {"c130", {0, 0, "PROP", 734, 8}},
      {"c130", {0.5, 0, "PROP", 1020, 10}},
      {"tu95", {0.5, 0, "PROP", 734, 8}},
      {"huey", {0, 0, "N1", 70, 1}},
      {"huey", {0.8, 0, "ROTOR", 324, 3}},
      {"v1", {1, 0, "PULSE", 45, 4}},
      {"v1", {1, 160, "PULSE", 45, 4}},
      {"v1", {1, 250, "PULSE", 45, 4}},
      {"v1", {1, 0, "PEAK", 2.3, 0.2}},  // pulsejets are said not to pass 2.2 to 2.4
  };
  return table;
}

// A note that has to be there, at a pitch worked out by hand from rated speed,
// gear ratio and blade or cylinder count.
struct Note {
  double lever, airspeed;
  Stem stem;
  double hz;
  double bearing;     // degrees off the nose
  double prominence;  // dB above its surroundings
  const char* what;
};

const std::multimap<std::string, Note>& notes() {
  constexpr Stem Prop = Stem::Propeller, Exhaust = Stem::Exhaust, Inlet = Stem::Inlet;
  static const std::multimap<std::string, Note> table = {
      {"cessna172", {1, 60, Prop, 2700 / 60.0 * 2, 90, 15, "blade passing"}},
      {"cessna172", {1, 60, Exhaust, 2700 / 60.0 * 2, 90, 8, "four cylinders firing"}},
      {"rotax912", {1, 55, Prop, 5800 / 60.0 * 21 / 51 * 3, 90, 15, "blade passing"}},
      {"rotax912", {1, 55, Exhaust, 5800 / 60.0 * 2, 90, 8, "four cylinders firing"}},
      {"sr22", {1, 0, Prop, 2700 / 60.0 * 3, 90, 15, "blade passing"}},
      {"beaver", {1, 0, Exhaust, 2300 / 60.0 * 4.5, 90, 8, "nine cylinders firing"}},
      {"beaver", {1, 0, Prop, 2300 / 60.0 * 2, 90, 15, "blade passing"}},
      {"corsair", {1, 0, Prop, 2700 / 60.0 / 2 * 3, 90, 15, "blade passing"}},
      {"spitfire", {1, 0, Exhaust, 3000 / 60.0 * 3, 90, 8, "the near bank firing"}},
      {"spitfire", {1, 0, Prop, 3000 / 60.0 * 21 / 44 * 4, 90, 15, "blade passing"}},
      {"mustang", {1, 0, Exhaust, 3000 / 60.0 * 3, 90, 8, "the near bank firing"}},
      {"mustang", {1, 0, Prop, 3000 / 60.0 * 23 / 48 * 4, 90, 15, "blade passing"}},
      {"nieuport28", {1, 55, Prop, 1350 / 60.0 * 2, 90, 12, "blade passing"}},
      {"nieuport28", {1, 55, Exhaust, 1350 / 60.0 * 4.5, 0, 8, "nine cylinders firing"}},
      {"b737", {0, 0, Inlet, 0.200 * 5175 / 60 * 24, 40, 10, "fan"}},
      {"b737", {0, 0, Inlet, 0.595 * 14460 / 60 * 38, 40, 10, "core compressor"}},
      {"b757", {0, 0, Inlet, 0.215 * 4500 / 60 * 22, 40, 10, "fan hum"}},
      {"b757", {0, 0, Inlet, 0.47 * 7000 / 60 * 40, 40, 10, "middle spool"}},
      {"b777", {0, 0, Inlet, 0.210 * 2355 / 60 * 22, 40, 10, "fan hum"}},
      {"b777", {0, 0, Inlet, 0.660 * 9332 / 60 * 28, 40, 10, "core compressor"}},
      {"b777x", {0, 0, Inlet, 0.200 * 2355 / 60 * 16, 40, 8, "fan hum"}},
      {"a380", {0, 0, Inlet, 0.205 * 2900 / 60 * 24, 40, 8, "fan hum"}},
      {"a380", {0, 0, Inlet, 0.50 * 8300 / 60 * 36, 40, 10, "middle spool"}},
      {"a380", {0, 0, Inlet, 0.62 * 12200 / 60 * 50, 40, 10, "fast spool"}},
      {"a350", {0, 0, Inlet, 0.200 * 2700 / 60 * 22, 40, 8, "fan hum"}},
      {"b747", {0, 0, Inlet, 0.225 * 3280 / 60 * 38, 40, 10, "fan hum"}},
      {"b787", {0, 0, Inlet, 0.213 * 2560 / 60 * 18, 40, 8, "fan hum"}},
      {"b727", {0, 0, Inlet, 0.300 * 8590 / 60 * 27, 40, 10, "fan"}},
      {"concorde", {0, 0, Inlet, 0.300 * 6500 / 60 * 31, 40, 10, "first compressor stage"}},
      {"f104", {0, 0, Inlet, 0.670 * 7460 / 60 * 21, 40, 10, "first compressor stage"}},
      {"f16", {0, 0, Inlet, 0.380 * 8700 / 60 * 32, 40, 10, "fan"}},
      {"pc12", {0.8, 0, Prop, 1700 / 60.0 * 4, 90, 15, "blade passing"}},
      {"c130", {0.8, 0, Prop, 1020 / 60.0 * 4, 90, 15, "blade passing"}},
      {"c130", {0, 0, Prop, 734 / 60.0 * 4, 90, 12, "blade passing at ground idle"}},
      {"tu95", {0.8, 0, Prop, 734 / 60.0 * 4, 90, 12, "blade passing of one rotor"}},
      {"tu95", {0.8, 0, Prop, 734 / 60.0 * 8, 20, 10, "rotor chopping rotor, dead ahead"}},
      {"huey", {0.8, 0, Prop, 324 / 60.0 * 2, 90, 10, "main rotor"}},
      {"huey", {0.8, 0, Prop, 1654 / 60.0 * 2, 90, 5, "tail rotor"}},
      {"v1", {1, 0, Exhaust, 45, 100, 8, "the pulse"}},
  };
  return table;
}

// Aircraft whose fans saw at take-off power, and the 100 % speed of that fan.
const std::map<std::string, std::pair<double, int>> sawtoothFans = {{"b737", {5175, 24}}, {"b757", {4500, 22}}, {"b777", {2355, 22}}, {"b777x", {2355, 16}}, {"b747", {3280, 38}}};

// Starting a gas turbine: the dial to watch, the speed at which the fuel goes
// in, the temperature that must not be passed, and whether fuel before the core
// turns at all ruins the start. A helicopter's fuel control and the two old
// single-minded turbojets look after themselves better than a big fan does.
// `motoring` is how long the crew keeps turning a bowed rotor before the fuel;
// by hand nobody has to.
struct StartMark {
  const char* dial;
  double fuelOn;
  const char* thermometer;
  double limit;
  bool forgiving;
  double motoring = 0;
};
const std::map<std::string, StartMark> startMarks = {
    {"b737", {"N2", 25, "EGT", 725, false}},   {"b757", {"N3", 25, "EGT", 570, false}},   {"b777", {"N2", 22, "EGT", 750, false, 18}},
    {"b777x", {"N2", 22, "EGT", 750, false, 22}},  {"a380", {"N3", 25, "EGT", 700, false}},   {"a350", {"N3", 25, "EGT", 700, false}},
    {"b747", {"N2", 20, "EGT", 750, false}},   {"b787", {"N2", 20, "EGT", 750, false, 30}},   {"b727", {"N2", 20, "EGT", 350, false}},
    {"concorde", {"N2", 11, "EGT", 550, false}}, {"f104", {"RPM", 10, "EGT", 800, false}}, {"f16", {"N2", 20, "FTIT", 935, false}},
    {"pc12", {"NG", 13, "ITT", 1000, true}},   {"c130", {"RPM", 16, "TIT", 850, false}},  {"tu95", {"RPM", 18, "EGT", 600, false}},
    {"huey", {"N1", 10, "EGT", 760, true}},
};

// --------------------------------------------------------------- listening

// A radial's idle is louder one moment and softer the next as single cylinders
// catch well or badly; a few seconds are not a fair sample of it.
constexpr double kIdleSeconds = 16.0;

struct Heard {
  double db = 0, dba = 0, clickiness = 0;
  SignalStats stats;
  Spectrum spectrum;
  Telemetry gauges;  // averaged: a piston engine never idles at one exact speed
};

// A click is a corner in the waveform: compare the sharpest bend with the
// sharpest bends the sound makes all the time.
double clickiness(const std::vector<double>& x) {
  std::vector<double> bend;
  for (std::size_t i = 2; i < x.size(); ++i) bend.push_back(std::abs(x[i] - 2.0 * x[i - 1] + x[i - 2]));
  const double worst = *std::max_element(bend.begin(), bend.end());
  const auto usual = bend.begin() + static_cast<std::ptrdiff_t>(bend.size() * 999 / 1000);
  std::nth_element(bend.begin(), usual, bend.end());
  return worst / (*usual + 1e-9);
}

Heard listen(Engine& engine, double seconds, const Aspect& aspect, int onlyStem = -1) {
  std::vector<double> x;
  std::array<StemFrame, kBlock> block;
  bool finite = true;
  std::array<double, std::tuple_size_v<decltype(Telemetry::gauges)>> dials{};
  int blocks = 0;
  while (static_cast<double>(x.size()) * kDt < seconds) {
    engine.process(block, aspect);
    const Telemetry now = engine.telemetry();
    for (std::size_t g = 0; g < dials.size(); ++g) dials[g] += now.gauges[g].value;
    ++blocks;
    for (const StemFrame& f : block) {
      double sum = 0.0;
      for (int k = 0; k < kStemCount; ++k)
        if (onlyStem < 0 || onlyStem == k) sum += f.pa[static_cast<std::size_t>(k)];
      finite = finite && std::isfinite(sum);
      x.push_back(sum);
    }
  }
  check(finite, "every sample is a finite number");
  Heard h;
  h.spectrum = analyze(x, 32768);
  h.stats = measure(x);
  h.clickiness = clickiness(x);
  h.db = 10.0 * std::log10(h.spectrum.totalPower() / 4e-10 + 1e-12);
  h.dba = 10.0 * std::log10(aWeightedPower(h.spectrum) / 4e-10 + 1e-12);
  h.gauges = engine.telemetry();
  for (std::size_t g = 0; g < dials.size(); ++g) h.gauges.gauges[g].value = dials[g] / blocks;
  return h;
}

double reading(const Telemetry& t, const std::string& label) {
  for (int i = 0; i < t.gaugeCount; ++i)
    if (t.gauges[static_cast<std::size_t>(i)].label == label) return t.gauges[static_cast<std::size_t>(i)].value;
  check(false, "there is a gauge called " + label);
  return 0.0;
}

Aspect towards(double degrees, double airspeed = 0.0) {
  Aspect a;
  a.toListener = {std::cos(degrees * kPi / 180.0), std::sin(degrees * kPi / 180.0), 0.0};
  a.airspeed = airspeed;
  return a;
}

double firstGauge(const Engine& engine) { return engine.telemetry().gauges[0].value; }

bool isPiston(const Aircraft& a) { return a.family == "Light piston" || a.family == "Radial" || a.family == "V-12" || a.family == "Rotary"; }

// ------------------------------------------------------------------- tests

std::array<Heard, 3> testSteadyRunning(const Aircraft& aircraft, const Aspect& side) {
  const bool pulsejet = aircraft.id == "v1";
  std::array<Heard, 3> run;
  const std::array<double, 3> levers = {0.0, 0.5, 1.0};
  for (std::size_t i = 0; i < 3; ++i) {
    auto engine = aircraft.makeEngine(11);
    engine->settle(levers[i]);
    check(engine->telemetry().phase == Phase::Running, "settle leaves it running");
    run[i] = listen(*engine, i == 0 ? kIdleSeconds : 4.0, side);
    std::printf("  lever %.1f: %5.1f dB, %5.1f dB(A), kurtosis %.1f, clickiness %.1f |", levers[i], run[i].db, run[i].dba, run[i].stats.kurtosis, run[i].clickiness);
    for (int g = 0; g < run[i].gauges.gaugeCount; ++g) {
      const Gauge& gauge = run[i].gauges.gauges[static_cast<std::size_t>(g)];
      std::printf(" %s %.0f%s", gauge.label, gauge.value, gauge.unit);
      check(std::isfinite(gauge.value) && gauge.fraction > -0.05 && gauge.fraction < 1.25, std::string("gauge ") + gauge.label + " in range");
    }
    std::printf("\n");
    check(run[i].db > 80.0 && run[i].db < 185.0, "believable level at 1 m");
    // Impulsive is fine, clicking is not; only the pulsejet is a string of bangs.
    check(run[i].stats.kurtosis < (pulsejet ? 60.0 : 7.0), "no string of clicks");
    // The shocks of a supersonic jet crackle: sharper than usual, but no click.
    const bool crackles = !aircraft.special.empty() && i == 2;
    if (!pulsejet) check(run[i].clickiness < (isPiston(aircraft) || crackles ? 6.0 : 2.5), "no single click");
  }
  check(run[1].dba > run[0].dba + (pulsejet ? 0.0 : 5.0), "half power is louder than idle");
  check(run[2].dba > run[1].dba + (pulsejet ? 0.0 : 3.0), "full power is louder than half");
  return run;
}

void testDialsAndNotes(const Aircraft& aircraft) {
  const auto [firstDial, lastDial] = dials().equal_range(aircraft.id);
  check(firstDial != lastDial, "there is a dial to check");
  for (auto it = firstDial; it != lastDial; ++it) {
    const Dial& d = it->second;
    auto engine = aircraft.makeEngine(5);
    engine->settle(d.lever);
    listen(*engine, 6.0, towards(90, d.airspeed));
    const double shown = reading(listen(*engine, 4.0, towards(90, d.airspeed)).gauges, d.gauge);
    std::printf("  lever %.1f at %.0f m/s: %s %.1f (documented %.1f)\n", d.lever, d.airspeed, d.gauge, shown, d.value);
    checkNear(shown, d.value, d.tolerance, std::string(d.gauge) + " reads as documented");
  }

  const auto [firstNote, lastNote] = notes().equal_range(aircraft.id);
  check(firstNote != lastNote, "there is a note to check");
  for (auto it = firstNote; it != lastNote; ++it) {
    const Note& n = it->second;
    auto engine = aircraft.makeEngine(5);
    engine->settle(n.lever);
    const Aspect aspect = towards(n.bearing, n.airspeed);
    listen(*engine, 6.0, aspect);
    const Heard h = listen(*engine, 6.0, aspect, static_cast<int>(n.stem));
    const double found = h.spectrum.prominenceDb(n.hz, std::max(2.0, (aircraft.id == "v1" ? 0.08 : 0.012) * n.hz));
    std::printf("  %s: %.1f Hz stands %.0f dB clear\n", n.what, n.hz, found);
    check(found > n.prominence, std::string(n.what) + " is audible at its proper pitch");
  }

  // Dead ahead both banks are heard alike and an even firing order leaves
  // nothing below the firing rate; two cylinders firing at once would.
  static const std::map<std::string, std::pair<double, int>> evenFiring = {{"cessna172", {60, 4}}, {"rotax912", {55, 4}}, {"sr22", {0, 6}}, {"corsair", {0, 18}}};
  if (const auto fires = evenFiring.find(aircraft.id); fires != evenFiring.end()) {
    auto engine = aircraft.makeEngine(5);
    engine->settle(1.0);
    listen(*engine, 6.0, towards(0, fires->second.first));
    const Heard h = listen(*engine, 6.0, towards(0, fires->second.first), static_cast<int>(Stem::Exhaust));
    const double rate = reading(h.gauges, "RPM") / 120.0 * fires->second.second;
    const auto line = [&](double hz) { return 10.0 * std::log10(h.spectrum.bandPower(hz - 4.0, hz + 4.0)); };
    std::printf("  firing at %.1f Hz stands %.0f dB above half that rate\n", rate, line(rate) - line(0.5 * rate));
    check(line(rate) > line(0.5 * rate) + 12.0, "every cylinder fires in its own time");
  }

  // A casing hums along; it does not sing over the exhaust and the propeller.
  if (isPiston(aircraft)) {
    const auto solo = [&](Stem stem) {
      auto engine = aircraft.makeEngine(5);
      engine->settle(1.0);
      return listen(*engine, 3.0, towards(aircraft.rampBearing), static_cast<int>(stem)).db;
    };
    const double casing = solo(Stem::Mechanical), others = std::max(solo(Stem::Exhaust), solo(Stem::Propeller));
    std::printf("  machinery %.0f dB, exhaust or propeller %.0f dB\n", casing, others);
    check(casing < others, "the machinery is not the loudest part");
  }

  // Buzz-saw: every multiple of the fan's own rotation, only with supersonic tips.
  if (const auto fan = sawtoothFans.find(aircraft.id); fan != sawtoothFans.end()) {
    const auto comb = [&](double lever) {
      auto engine = aircraft.makeEngine(5);
      engine->settle(lever);
      const Heard h = listen(*engine, 6.0, towards(45), static_cast<int>(Stem::Inlet));
      const double turns = 0.01 * reading(h.gauges, "N1") * fan->second.first / 60.0;
      std::vector<double> lines;
      for (int order = 2; order < fan->second.second; ++order) lines.push_back(h.spectrum.prominenceDb(order * turns, 3.0));
      std::nth_element(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(lines.size() / 2), lines.end());
      return lines[lines.size() / 2];
    };
    const double power = comb(1.0), taxi = comb(0.3);
    std::printf("  buzz-saw lines stand %.0f dB clear at full power, %.0f dB at low power\n", power, taxi);
    check(power > 10.0 && taxi < 7.0, "buzz-saw at take-off and only there");
  }

  if (aircraft.family == "Large turbofan" || aircraft.family == "Airliner") {
    const auto stem = [&](Stem which, double bearing) {
      auto engine = aircraft.makeEngine(5);
      engine->settle(1.0);
      return listen(*engine, 2.0, towards(bearing), static_cast<int>(which)).db;
    };
    check(stem(Stem::Inlet, 40) > stem(Stem::Inlet, 140) + 3.0, "the fan is heard ahead");
    check(stem(Stem::Jet, 140) > stem(Stem::Jet, 40) + 6.0, "the jet is heard behind");
  }
}

void testStartAndStop(const Aircraft& aircraft, const Aspect& side, const Heard& settledIdle) {
  std::array<StemFrame, kBlock> block;
  for (std::uint64_t seed : {1u, 2u}) {
    auto engine = aircraft.makeEngine(seed);
    engine->process(block, side);
    check(engine->telemetry().phase == Phase::Off && block[5].pa == StemFrame{}.pa, "silent until started");
    const auto atRest = [&](const std::string& when) {
      const Telemetry t = engine->telemetry();
      check(std::abs(firstGauge(*engine)) < 0.05, "the first dial reads nothing " + when);
      if (!isPiston(aircraft)) return;
      // A rotary has no intake manifold to measure.
      const bool gauged = std::any_of(t.gauges.begin(), t.gauges.end(), [](const Gauge& g) { return std::string(g.label) == "MAP"; });
      check(gauged == (aircraft.id != "nieuport28"), "a pressure gauge where there is a pressure to read");
      if (gauged) checkNear(reading(t, "MAP"), 29.9, 1.0, "manifold pressure is that of the day " + when);
      check(reading(t, "EGT") < 100.0, "nothing is hot " + when);
    };
    atRest("before the start");
    engine->setThrottle(0.0);
    engine->start();
    double seconds = 0.0;
    while (engine->telemetry().phase != Phase::Running && seconds < 3.0 * aircraft.startSeconds) {
      engine->process(block, side);
      seconds += kBlock * kDt;
    }
    std::printf("  seed %d: running after %.1f s (listed as %.0f s)\n", static_cast<int>(seed), seconds, aircraft.startSeconds);
    check(engine->telemetry().phase == Phase::Running, "it starts");
    checkNear(seconds, aircraft.startSeconds, 2.0 + 0.2 * aircraft.startSeconds, "it takes as long as listed to start");
    listen(*engine, 6.0, side);
    const Heard idle = listen(*engine, 3.0, side);
    const double want = settledIdle.gauges.gauges[0].value;
    checkNear(idle.gauges.gauges[0].value, want, 0.15 * want + 0.5, "a started engine finds its idle speed");
    checkNear(idle.db, settledIdle.db, 4.0, "a started engine idles like a settled one");

    // Switched off and on again before it has stopped: nothing may jump.
    engine->stop();
    for (double t = 0.0; t < 0.15 * aircraft.startSeconds; t += kBlock * kDt) engine->process(block, side);
    double biggestStep = 0.0, last = firstGauge(*engine);
    const double before = last;
    engine->start();
    for (double t = 0.0; t < 2.0 * aircraft.startSeconds; t += kBlock * kDt) {
      engine->process(block, side);
      const double now = firstGauge(*engine);
      if (aircraft.id != "v1") biggestStep = std::max(biggestStep, std::abs(now - last));
      last = now;
    }
    check(biggestStep < 0.05 * std::max(before, want), "restarting while it runs down is smooth: step " + std::to_string(biggestStep));
    check(engine->telemetry().phase == Phase::Running, "it restarts while running down");

    engine->stop();
    seconds = 0.0;
    while (engine->telemetry().phase != Phase::Off && seconds < 150.0) {
      engine->process(block, side);
      seconds += kBlock * kDt;
    }
    std::printf("  seed %d: stopped after %.1f s\n", static_cast<int>(seed), seconds);
    check(engine->telemetry().phase == Phase::Off, "it stops");
    for (double t = 0.0; t < 30.0; t += kBlock * kDt) engine->process(block, side);
    atRest("after the stop");
  }

  // The first moment of a start is the starter, not an explosion.
  if (isPiston(aircraft) && aircraft.id != "corsair") {  // whose starter fires a cartridge
    auto engine = aircraft.makeEngine(3);
    engine->start();
    const Heard first = listen(*engine, 0.1, side), cranking = listen(*engine, 0.4, side);
    check(first.stats.peak < 2.0 * cranking.stats.peak + 0.5, "no bang when the starter engages: " + std::to_string(first.stats.peak) + " Pa, then " + std::to_string(cranking.stats.peak) + " Pa");
  }
}

Gauge dialOf(const Telemetry& t, const std::string& label) {
  for (int i = 0; i < t.gaugeCount; ++i)
    if (label == t.gauges[static_cast<std::size_t>(i)].label) return t.gauges[static_cast<std::size_t>(i)];
  return {};
}

// What a start sounds like, after recordings of a CFM56, a GE90 and a JetRanger:
// a starter blows or whirs and does not play a note, a good light-off swells
// without a bang and burns steadily, and once the fuel is off the fan is the last to stop.
void testStartSounds(const Aircraft& aircraft, const Aspect& side) {
  const StartMark& mark = startMarks.at(aircraft.id);
  // Air hisses. Electric starters and the small starter turbines do whine.
  const bool whines = std::set<std::string>{"b787", "pc12", "huey", "f104", "f16", "tu95"}.contains(aircraft.id);
  std::array<StemFrame, kBlock> block;
  for (std::uint64_t seed : {1u, 2u, 3u}) {
    auto engine = aircraft.makeEngine(seed);
    engine->start();
    std::vector<double> cranking, burning;
    std::vector<double> catching;  // mean squares by blocks, from the fuel on
    double lit = 0.0, loudest = 0.0, settled = 0.0;
    for (double t = 0.0; t < 2.0 * aircraft.startSeconds && lit < 8.0; t += kBlock * kDt) {
      engine->process(block, side);
      const Telemetry now = engine->telemetry();
      if (dialOf(now, mark.thermometer).value > 60.0) lit += kBlock * kDt;
      const bool onlyTurning = !now.fuel && dialOf(now, mark.dial).value > 0.7 * mark.fuelOn;
      constexpr std::ptrdiff_t kMoment = 38;  // 50 ms
      double power = 0.0;
      for (const StemFrame& f : block) {
        const double x = f[Stem::Exhaust] + f[Stem::Inlet] + f[Stem::Mechanical];
        if (onlyTurning) cranking.push_back(x);
        if (lit > 1.0) burning.push_back(x);
        power += x * x / kBlock;
      }
      if (now.fuel) catching.push_back(power);
      if (std::ssize(catching) >= kMoment && lit < 4.0) {
        const double moment = std::accumulate(catching.end() - kMoment, catching.end(), 0.0) / kMoment;
        (lit < 2.0 ? loudest : settled) = std::max(lit < 2.0 ? loudest : settled, moment);
      }
    }
    const Spectrum starter = analyze(cranking, 8192);
    const double note = starter.peakHz(200.0, 12000.0);
    const double share = starter.bandPower(note - 18.0, note + 18.0) / starter.totalPower();
    const double pops = measure(burning).kurtosis;
    std::printf("  seed %d: strongest note of the starter %.0f Hz, %.0f %% of its sound; kurtosis after light-off %.1f\n", static_cast<int>(seed), note, 100.0 * share, pops);
    const std::string label = ", seed " + std::to_string(seed);
    check(share < (whines ? 0.35 : 0.06), "the starter does not play a single note" + label);
    check(pops < 4.5, "a good light-off burns steadily" + label);  // 3 is steady noise
    // The roar just after light-off wavers by 3 dB on its own. The bang this is here to catch was up to 13.
    check(loudest < 2.5 * settled, "a good light-off does not bang: " + std::to_string(10.0 * std::log10(loudest / settled)) + " dB above what follows" + label);
  }
  for (const int blocks : {150, 375}) {  // 0.2 and 0.5 s
    auto engine = aircraft.makeEngine(1);
    engine->setStarter(true);
    double last = 0.0, now = 0.0;
    for (int i = 0; i < 20000; ++i) {
      if (i == blocks) engine->setStarter(false);
      engine->process(block, side);
      now = 0.0;
      for (const StemFrame& f : block) now = std::max(now, std::abs(f[Stem::Mechanical]));
      if (now > 0.0) last = now;
    }
    check(now == 0.0 && last < 0.05, "a starter let go early dies away and is not cut off: " + std::to_string(last) + " Pa at the end");
  }
  if (aircraft.engine.find("turbofan") == std::string::npos) return;
  auto engine = aircraft.makeEngine(1);
  engine->settle(0.0);
  engine->stop();
  while (dialOf(engine->telemetry(), mark.dial).value > 0.2) engine->process(block, side);
  check(dialOf(engine->telemetry(), "N1").value > 0.2, "the core stops before the fan");
}

// Someone at the two controls.
struct Hand {
  Hand(Engine& e, const Aircraft& a, const Aspect& from) : engine(e), aircraft(a), aspect(from) {}

  Engine& engine;
  const Aircraft& aircraft;
  const Aspect& aspect;
  double seconds = 0.0, hottest = 0.0, itch = 0.0;
  double reaction = 0.5;    // s from the coach's word to the key
  double fuelledAt = -1.0;  // speed at which the fuel went in, %
  std::set<Advice> seen;
  std::array<StemFrame, kBlock> block{};

  Telemetry now() const { return engine.telemetry(); }
  void step() {
    engine.process(block, aspect);
    seconds += kBlock * kDt;
    const Telemetry t = now();
    seen.insert(t.advice);
    if (t.phase == Phase::Running && !t.fuel) fail("it runs with the fuel off");
    if (const auto mark = startMarks.find(aircraft.id); mark != startMarks.end()) hottest = std::max(hottest, reading(t, mark->second.thermometer));
  }
  void wait(double howLong) {
    for (const double until = seconds + howLong; seconds < until;) step();
  }
  void fail(const std::string& what) {
    if (!failed) check(false, what + ", after " + std::to_string(seconds) + " s");
    failed = true;
  }
  bool failed = false;
  // Until it runs, or patience is at an end.
  bool await(double patience) {
    for (const double until = seconds + patience; seconds < until && now().phase != Phase::Running;) step();
    return now().phase == Phase::Running;
  }
  // Does what the coach says and nothing else, a little late.
  bool obey(double patience) {
    itch = 0.0;
    for (const double until = seconds + patience; seconds < until && now().phase != Phase::Running;) {
      step();
      const Telemetry t = now();
      const Advised says = coach(t, aircraft.start);
      itch = says.key != 0 ? itch + kBlock * kDt : 0.0;
      if (itch < reaction) continue;
      itch = 0.0;
      if (says.key == ' ') {
        if (const auto mark = startMarks.find(aircraft.id); !t.starter && mark != startMarks.end() && reading(t, mark->second.dial) > 21.0) fail("the coach sends the starter into an engine that turns too fast for it");
        engine.setStarter(!t.starter);
      } else {
        if (const auto mark = startMarks.find(aircraft.id); !t.fuel && mark != startMarks.end()) fuelledAt = reading(t, mark->second.dial);
        engine.setFuel(!t.fuel);
      }
    }
    return now().phase == Phase::Running;
  }
};

void testStartByHand(const Aircraft& aircraft, const Aspect& side) {
  const auto mark = startMarks.find(aircraft.id);
  const bool turbine = mark != startMarks.end();
  // Whoever reads the line for the first time needs a moment.
  for (const double reaction : {0.5, 1.8}) {
    auto engine = aircraft.makeEngine(21);
    Hand hand(*engine, aircraft, side);
    hand.reaction = reaction;
    engine->setThrottle(0.0);
    hand.step();
    if (turbine) {
      check(dialOf(hand.now(), mark->second.dial).mark > 0.0, "the dial that matters is marked");
      const Gauge heat = dialOf(hand.now(), mark->second.thermometer);
      check(heat.mark > 0.0, "and so is the limit");
      checkNear(heat.mark * heat.value / std::max(heat.fraction, 1e-6), mark->second.limit, 5.0, "at the right temperature");
    }
    const bool runs = hand.obey(2.0 * aircraft.startSeconds + 10.0);
    std::printf("  by hand: running after %.1f s, fuel at %.1f %%, hottest %.0f C\n", hand.seconds, hand.fuelledAt, hand.hottest);
    check(runs, "doing what the coach says starts it");
    // Too slow for the Corsair's one short kick, and it takes a second cartridge.
    const double again = aircraft.id == "corsair" && reaction > 1.0 ? 12.0 : 0.0;
    checkNear(hand.seconds, aircraft.startSeconds - (turbine ? mark->second.motoring : 0.0), 2.0 + 2.0 * reaction + 0.2 * aircraft.startSeconds + again, "in about the usual time");
    if (turbine) {
      checkNear(hand.fuelledAt, mark->second.fuelOn, 3.0, "fuel went in at the published speed");
      check(hand.hottest < mark->second.limit, "and it stayed cool enough");
      check(!hand.seen.contains(Advice::Hot) && !hand.seen.contains(Advice::Hung), "without a complaint");
    }
    // The same control shuts it down.
    engine->setFuel(false);
    if (aircraft.start.fuel.find("IGNITION") == std::string::npos) hand.wait(20.0);
    else hand.wait(5.0);
    check(hand.now().phase != Phase::Running, "taking the fuel away stops it");
  }
  {
    auto engine = aircraft.makeEngine(22);
    Hand hand(*engine, aircraft, side);
    hand.step();
    engine->setStarter(true);
    hand.wait(turbine ? aircraft.startSeconds : 12.0);
    check(hand.now().phase != Phase::Running, "no fuel, no fire");
    if (turbine) check(hand.hottest < 60.0 && reading(hand.now(), mark->second.dial) < 0.5 * 100.0, "the starter alone only motors it");
    // Late is slow, not harmful.
    if (turbine) {
      engine->setFuel(true);
      check(hand.obey(2.0 * aircraft.startSeconds), "fuel that comes late still lights");
      check(hand.hottest < mark->second.limit, "and burns cool");
    }
  }
  // No two engines catch alike; the crew has to cope with all of them, at rest
  // or still running down.
  if (isPiston(aircraft)) {
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
      auto engine = aircraft.makeEngine(seed);
      Hand hand(*engine, aircraft, side);
      for (const double pause : {0.5, 0.1, 1.5}) {
        engine->start();
        check(hand.await(3.0 * aircraft.startSeconds), "the crew starts engine " + std::to_string(seed));
        hand.wait(2.0);
        engine->stop();
        hand.wait(pause * aircraft.startSeconds);
      }
    }
  }
  // Everything at once: fuel first, then the starter.
  if (!turbine && aircraft.id != "v1") {
    auto engine = aircraft.makeEngine(24);
    Hand hand(*engine, aircraft, side);
    engine->setFuel(true);
    hand.wait(aircraft.id == "sr22" ? 12.0 : 0.1);
    engine->setStarter(true);
    hand.wait(10.0);
    const bool flooded = hand.seen.contains(Advice::Flooded), kicked = hand.seen.contains(Advice::KickedBack);
    std::printf("  all at once: %s\n", kicked ? "kicked back" : flooded ? "flooded" : hand.now().phase == Phase::Running ? "runs" : "nothing");
    if (aircraft.id == "beaver") check(kicked, "sparks before the fourth blade kick it back");
    else if (aircraft.id == "rotax912") check(hand.now().phase == Phase::Running, "ignition on before cranking is how it should be");
    else check(flooded, "fuel too soon floods it");
    check(hand.obey(60.0), "and the coach gets it going");
  }
  if (turbine) {
    auto engine = aircraft.makeEngine(23);
    Hand hand(*engine, aircraft, side);
    hand.step();
    engine->setFuel(true);
    engine->setStarter(true);
    for (int i = 0; i < 4 && !hand.seen.contains(Advice::Hot) && !hand.seen.contains(Advice::Hung) && hand.now().phase != Phase::Running; ++i) hand.wait(0.25 * aircraft.startSeconds);
    const bool spoilt = hand.seen.contains(Advice::Hot) || hand.seen.contains(Advice::Hung);
    std::printf("  fuel before the starter: %s, hottest %.0f C\n", spoilt ? "spoilt" : "it got away with it", hand.hottest);
    if (!mark->second.forgiving) check(spoilt && hand.hottest > mark->second.limit, "fuel at once cooks it");
    if (spoilt) {
      check(hand.obey(4.0 * aircraft.startSeconds + 60.0), "and the coach gets it out of that");
      std::printf("  recovered after %.0f s\n", hand.seconds);
    }
  }
}

// Clumsy hands. Nothing they do may leave an engine that neither the coach nor
// the crew can start, or one that is stuck without a word.
void testClumsyHands(const Aircraft& aircraft, const Aspect& side) {
  const bool turbine = startMarks.contains(aircraft.id);
  const double usual = aircraft.startSeconds, rescue = turbine ? 4.0 * usual + 60.0 : 60.0;
  const auto label = [](double x) { return " (" + std::to_string(x) + ")"; };

  // The starter goes out too soon.
  int saved = 0;
  if (turbine) {
    for (double share = 0.30; share < 0.95; share += 0.08) {
      auto engine = aircraft.makeEngine(31);
      Hand hand(*engine, aircraft, side);
      engine->setStarter(true);
      while (hand.now().advice != Advice::FuelNow && hand.seconds < 2.0 * usual) hand.step();
      engine->setFuel(true);
      while (hand.seconds < share * usual) hand.step();
      if (hand.now().phase != Phase::Running) engine->setStarter(false);
      for (const double until = hand.seconds + 2.0 * usual; hand.seconds < until && coach(hand.now(), aircraft.start).key == 0 && hand.now().phase != Phase::Running;) hand.step();
      const bool quiet = hand.now().phase == Phase::Starting && coach(hand.now(), aircraft.start).key == 0;
      check(!quiet, "without its starter it runs or complains" + label(share));
      saved += hand.now().phase == Phase::Running;
      check(hand.obey(rescue), "and the coach saves it" + label(share));
    }
    std::printf("  starter out early: %d of 9 made it alone\n", saved);
  }

  // The crew takes over a mess.
  for (const double when : {0.1, 0.35, 0.6, 1.2}) {
    auto engine = aircraft.makeEngine(32);
    Hand hand(*engine, aircraft, side);
    engine->setFuel(true);
    engine->setStarter(true);
    hand.wait(when * usual);
    if (when > 0.5) engine->setStarter(false);
    hand.wait(0.1 * usual);
    engine->start();
    check(hand.await(rescue), "the crew saves a bad start" + label(when));
  }

  // Fuel off and on again at full power, as fast as fingers go and slower.
  for (const double gap : {0.0, 0.05, 0.3, 1.0}) {
    auto engine = aircraft.makeEngine(33);
    engine->settle(1.0);
    Hand hand(*engine, aircraft, side);
    engine->setThrottle(1.0);
    hand.wait(1.0);
    const double full = firstGauge(*engine);
    engine->setFuel(false);
    for (const double until = hand.seconds + gap; hand.seconds < until;) hand.step();
    engine->setFuel(true);
    double last = firstGauge(*engine), biggest = 0.0;
    for (int i = 0; i < 3000; ++i) {
      hand.step();
      const double now = firstGauge(*engine);
      biggest = std::max(biggest, std::abs(now - last));
      last = now;
    }
    if (aircraft.id != "v1") check(biggest < 0.03 * full, "a flick of the fuel makes the dial jump" + label(biggest));
    if (gap < 0.5) check(hand.now().phase == Phase::Running || hand.now().phase == Phase::Starting, "it catches again after a flick" + label(gap));
    check(hand.obey(rescue), "and the coach gets it running" + label(gap));
  }

  // Anything at all, for half a minute.
  for (std::uint64_t seed = 1; seed <= 4; ++seed) {
    Rng dice(seed * 977);
    auto engine = aircraft.makeEngine(40 + seed);
    Hand hand(*engine, aircraft, side);
    while (hand.seconds < 0.5 * usual + 15.0) {
      switch (static_cast<int>(dice.range(0.0, 7.0))) {
        case 0: case 1: engine->setStarter(!hand.now().starter); break;
        case 2: case 3: engine->setFuel(!hand.now().fuel); break;
        case 4: engine->setThrottle(dice.range(0.0, 1.0)); break;
        case 5: engine->start(); break;
        default: engine->setSpecial(dice.chance(0.5));
      }
      for (const double until = hand.seconds + dice.range(0.0, 0.12 * usual); hand.seconds < until;) {
        hand.step();
        for (const StemFrame& frame : hand.block)
          for (const double pa : frame.pa) if (!std::isfinite(pa)) hand.fail("not a number");
      }
    }
    engine->setSpecial(false);
    engine->setThrottle(0.0);
    if (seed % 2 == 0) engine->start();
    check(seed % 2 == 0 ? hand.await(rescue) : hand.obey(rescue), std::string(seed % 2 == 0 ? "the crew" : "the coach") + " starts it after any treatment" + label(static_cast<double>(seed)));
  }
}

void testLevers(const Aircraft& aircraft, const Aspect& side, const std::array<Heard, 3>& settled) {
  auto engine = aircraft.makeEngine(11);
  engine->settle(0.0);
  engine->setThrottle(1.0);
  listen(*engine, 25.0, side);
  const Heard up = listen(*engine, 4.0, side);
  engine->setThrottle(0.0);
  double slowest = 1e9;
  for (int i = 0; i < 50; ++i) slowest = std::min(slowest, listen(*engine, 0.5, side).gauges.gauges[0].value);
  std::printf("  closing the throttle, it dips to %.0f %% of idle\n", 100.0 * slowest / settled[0].gauges.gauges[0].value);
  if (aircraft.id != "v1") check(slowest > 0.85 * settled[0].gauges.gauges[0].value, "closing the throttle does not choke it");
  const Heard down = listen(*engine, kIdleSeconds, side);
  if (aircraft.id != "v1") {
    checkNear(up.gauges.gauges[0].value, settled[2].gauges.gauges[0].value, 0.02 * settled[2].gauges.gauges[0].value, "opening the throttle reaches full power");
    checkNear(down.gauges.gauges[0].value, settled[0].gauges.gauges[0].value, 0.05 * settled[0].gauges.gauges[0].value, "closing it returns to idle");
  }
  checkNear(up.dba, settled[2].dba, 1.5, "and full power sounds as it should");
  checkNear(down.dba, settled[0].dba, 2.0, "and idle sounds as it should");

  if (aircraft.special == "afterburner" || aircraft.special == "reheat") {
    engine->setThrottle(1.0);
    listen(*engine, 25.0, side);
    for (const double bearing : {60.0, 90.0, 120.0, 150.0, 170.0}) {
      engine->setSpecial(false);
      listen(*engine, 3.0, towards(bearing));
      const double dry = listen(*engine, 3.0, towards(bearing), static_cast<int>(Stem::Jet)).db;
      engine->setSpecial(true);
      listen(*engine, 5.0, towards(bearing));
      const Heard lit = listen(*engine, 3.0, towards(bearing), static_cast<int>(Stem::Jet));
      std::printf("  reheat adds %+.1f dB at %.0f degrees\n", lit.db - dry, bearing);
      checkNear(reading(lit.gauges, "REHEAT"), 100.0, 1.0, "the burner lights");
      check(lit.db > dry - 1.0, "reheat is not quieter in any direction");
      if (bearing == 90.0 && aircraft.family == "Fast jet") check(lit.db > dry + 3.0, "reheat is heard");
    }
    // The switch stays where the pilot left it.
    engine->stop();
    listen(*engine, 2.0, side);
    engine->start();
    listen(*engine, 2.0 * aircraft.startSeconds + 25.0, side);
    checkNear(reading(engine->telemetry(), "REHEAT"), 100.0, 1.0, "the burner relights after a restart");
  }
  if (aircraft.special == "blip switch") {
    engine->setThrottle(1.0);
    listen(*engine, 10.0, side);
    const Heard firing = listen(*engine, 0.7, side, static_cast<int>(Stem::Exhaust));
    engine->setSpecial(true);
    listen(*engine, 0.3, side);
    const Heard cut = listen(*engine, 0.7, side, static_cast<int>(Stem::Exhaust));
    check(cut.db < firing.db - 6.0, "the blip switch cuts the ignition");
    engine->setSpecial(false);
    listen(*engine, 6.0, side);
    checkNear(firstGauge(*engine), firing.gauges.gauges[0].value, 60.0, "and lets it pick up again");
    engine->setSpecial(true);
    listen(*engine, 40.0, side);
    check(engine->telemetry().phase == Phase::Off, "held down, it stops the engine");
  }
  if (aircraft.id == "a350") {
    // Fan flutter: no steady running on the ground between 67 and 79.7 % N1.
    for (const double lever : {0.60, 0.64, 0.68, 0.72}) {
      for (const bool crept : {false, true}) {
        auto parked = aircraft.makeEngine(5);
        parked->settle(crept ? 0.4 : lever);
        parked->setThrottle(lever);
        listen(*parked, crept ? 25.0 : 0.5, side);
        const double n1 = reading(parked->telemetry(), "N1");
        check(n1 < 67.3 || n1 > 79.4, "the fan does not dwell in its flutter band: " + std::to_string(n1));
      }
    }
  }
}

// In the cockpit, more throttle has to mean more noise from the first moment.
void testCockpit(const Aircraft& aircraft) {
  double before = 0, opening = 0, power = 0, closing = 0;
  for (std::uint64_t seed : {1u, 2u, 3u}) {
    SceneOptions o;
    o.view = View::Cockpit, o.seed = seed;
    Scene scene(aircraft, o);
    const auto energy = [&](double seconds) {
      std::vector<StereoFrame> f(static_cast<std::size_t>(seconds * kSampleRate));
      scene.render(f);
      double sum = 0.0;
      for (const StereoFrame& s : f) sum += square(s.left) + square(s.right);
      return sum / static_cast<double>(f.size());
    };
    scene.settle(0.0);
    before += energy(2.0);
    scene.setThrottle(1.0);
    opening += energy(0.5);
    energy(12.0);
    power += energy(1.0);
    scene.setThrottle(0.0);
    closing += energy(0.5);
  }
  std::printf("  cockpit: throttle opening %+.1f dB, full power %+.1f dB, throttle closing %+.1f dB\n", 10 * std::log10(opening / before), 10 * std::log10(power / before), 10 * std::log10(closing / power));
  check(opening > 0.6 * before, "opening the throttle does not hush the cockpit");
  check(closing < 1.6 * power, "closing it does not make the cockpit louder");
}

void testRecordings(const Aircraft& aircraft) {
  const auto record = [&](Scenario scenario, View view, std::uint64_t seed, double seconds, std::optional<Stem> solo = {}) {
    Performance p;
    p.scenario = scenario, p.scene.view = view, p.scene.seed = seed, p.seconds = seconds, p.solo = solo;
    return perform(aircraft, p);
  };
  const auto same = [](const std::vector<StereoFrame>& a, const std::vector<StereoFrame>& b) { return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(StereoFrame)) == 0; };
  const auto one = record(Scenario::RunUp, View::Ramp, 1, 3.0);
  check(same(one, record(Scenario::RunUp, View::Ramp, 1, 3.0)), "the same seed gives the same recording");
  check(!same(one, record(Scenario::RunUp, View::Ramp, 2, 3.0)), "another seed gives another engine");
  check(!same(one, record(Scenario::RunUp, View::Ramp, 1, 3.0, Stem::Mechanical)), "a solo is not the whole");

  const auto tour = record(Scenario::Tour, View::Ramp, 1, 0.0);
  for (const auto& audio : {one, tour, record(Scenario::RunUp, View::Cockpit, 1, 3.0), record(Scenario::Flyby, View::Flyby, 1, 0.0)}) {
    double peak = 0.0, sum = 0.0;
    for (const StereoFrame& f : audio) {
      peak = std::max({peak, std::abs(f.left), std::abs(f.right)});
      sum += f.left * f.left;
    }
    std::printf("  peak %.3f\n", peak);
    // The limiter holds 0.9; at 0.98 the samples are cut off flat.
    check(std::isfinite(sum) && peak < 0.97 && peak > 0.02, "a recording uses the range without clipping");
  }
  if (aircraft.special == "afterburner" || aircraft.special == "reheat") {
    // Full power from 9 s on, the burner from 15 to 21 s. A jet swells and fades
    // by a decibel or so from one moment to the next, hence three of them.
    double gain = 0.0;
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
      const auto jet = record(Scenario::RunUp, View::Ramp, seed, 21.0, Stem::Jet);
      const auto heard = [&](double from, double to) {
        double sum = 0.0;
        for (auto i = static_cast<std::size_t>(from * kSampleRate); i < static_cast<std::size_t>(to * kSampleRate); ++i) sum += square(jet[i].left);
        return 10.0 * std::log10(sum / ((to - from) * kSampleRate) + 1e-12);
      };
      const double dry = heard(13.0, 15.0), lit = heard(18.0, 20.5);
      std::printf("  run-up jet, engine %d: %.1f dB dry, %.1f dB with reheat\n", static_cast<int>(seed), dry, lit);
      gain += (lit - dry) / 3.0;
    }
    check(gain > (aircraft.family == "Fast jet" ? 3.0 : 0.7), "reheat comes on by itself in a run-up");
  }
  const auto level = [&](double from, double to) {
    double sum = 0.0;
    const auto a = static_cast<std::size_t>(from * static_cast<double>(tour.size())), b = static_cast<std::size_t>(to * static_cast<double>(tour.size()));
    for (std::size_t i = a; i < b; ++i) sum += tour[i].left * tour[i].left;
    return 10.0 * std::log10(sum / static_cast<double>(b - a) + 1e-12);
  };
  double loudest = -120.0;
  for (int i = 0; i < 20; ++i) loudest = std::max(loudest, level(i / 20.0, (i + 1) / 20.0));
  check(loudest > level(0.0, 0.01) + 10.0 && loudest > level(0.985, 1.0) + 10.0, "a tour begins and ends in quiet");
  double last = 0.0;
  for (std::size_t i = tour.size() - static_cast<std::size_t>(3 * kSampleRate); i < tour.size(); ++i) last = std::max(last, std::abs(tour[i].left));
  check(last > 0.001, "but not in a long silence");
}

void testFlyby(const Aircraft& aircraft) {
  // The pass itself, before any level riding.
  SceneOptions low;
  low.view = View::Flyby;
  Scene scene(aircraft, low);
  scene.settle(aircraft.flybyThrottle);
  std::vector<StereoFrame> pass(static_cast<std::size_t>(scene.passSeconds() * kSampleRate));
  scene.render(pass);
  constexpr auto kSecond = static_cast<std::size_t>(kSampleRate);
  std::vector<double> second(pass.size() / kSecond);
  for (std::size_t i = 0; i < second.size(); ++i) {
    for (std::size_t k = 0; k < kSecond; ++k) second[i] += square(pass[i * kSecond + k].left);
    second[i] = 10.0 * std::log10(second[i] / kSampleRate / 4e-10 + 1e-9);
  }
  const double loudest = *std::max_element(second.begin(), second.end());
  std::printf("  fly-by: %.0f dB arriving, %.0f dB overhead, %.0f dB leaving\n", second.front(), loudest, second.back());
  check(loudest > second.front() + 6.0 && loudest > second.back() + 6.0, "a fly-by swells and fades");
  check(second[1] < loudest - 5.0 && second[2] > second[0] - 6.0, "and approaches steadily");
}

void testSlap(const Aircraft& huey) {
  // Wop-wop: approaching, the loudness of the mid octaves pulses at 10.8 Hz.
  auto engine = huey.makeEngine(3);
  engine->settle(huey.flybyThrottle);
  Aspect aspect = towards(20, huey.flybySpeed);
  aspect.toListener = {aspect.toListener.x * 0.88, aspect.toListener.y * 0.88, -0.475};
  std::array<StemFrame, kBlock> block;
  for (int i = 0; i < 1500; ++i) engine->process(block, aspect);
  Biquad first, second;
  first.bandpass(250.0, 1.4), second.bandpass(250.0, 1.4);
  std::complex<double> pulse = 0.0;
  double total = 0.0;
  const double turn = kTwoPi * 324.0 / 60.0 * 2.0 * kDt;
  double phase = 0.0;
  for (int i = 0; i < 4500; ++i) {
    engine->process(block, aspect);
    phase = 324.0 / reading(engine->telemetry(), "ROTOR");
    for (int k = 0; k < kBlock; ++k) {
      double sum = 0.0;
      for (double v : block[static_cast<std::size_t>(k)].pa) sum += v;
      const double energy = square(second.process(first.process(sum)));
      total += energy, pulse += energy * std::polar(1.0, -turn / phase * (i * kBlock + k));
    }
  }
  const double depth = 2.0 * std::abs(pulse) / total;
  std::printf("  blade slap modulates the 250 Hz octave by %.0f %%\n", 100.0 * depth);
  check(depth > 0.4, "the rotor slaps");
}

}  // namespace

int main(int argc, char** argv) {
  const bool starts = argc == 3 && std::strcmp(argv[2], "starts") == 0;
  const Aircraft* aircraft = argc == 2 || starts ? findAircraft(argv[1]) : nullptr;
  if (!aircraft) {
    std::puts("usage: test_aircraft <aircraft id> [starts]");
    return 2;
  }
  const Aspect side = towards(aircraft->rampBearing);
  if (starts) {
    testStartByHand(*aircraft, side);
    testClumsyHands(*aircraft, side);
    return report((aircraft->id + " starts").c_str());
  }
  const auto settled = testSteadyRunning(*aircraft, side);
  testDialsAndNotes(*aircraft);
  testStartAndStop(*aircraft, side, settled[0]);
  testLevers(*aircraft, side, settled);
  testCockpit(*aircraft);
  testRecordings(*aircraft);
  testFlyby(*aircraft);
  if (aircraft->id == "huey") testSlap(*aircraft);
  if (startMarks.contains(aircraft->id)) testStartSounds(*aircraft, side);
  return report(aircraft->id.c_str());
}
