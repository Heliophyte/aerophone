#include "scenario.hpp"

#include <functional>

namespace aero {

const char* scenarioName(Scenario s) {
  switch (s) {
    case Scenario::Steady: return "steady";
    case Scenario::Start: return "start";
    case Scenario::Mistimed: return "mistimed";
    case Scenario::RunUp: return "runup";
    case Scenario::Shutdown: return "shutdown";
    case Scenario::Tour: return "tour";
    case Scenario::Flyby: return "flyby";
  }
  return "";
}

const char* scenarioDescription(Scenario s) {
  switch (s) {
    case Scenario::Steady: return "constant power (--throttle, default 0 = idle)";
    case Scenario::Start: return "cold start to a settled idle";
    case Scenario::Mistimed: return "one engine fuelled too early, then started properly (a few forgive it)";
    case Scenario::RunUp: return "idle, up to full power, back to idle";
    case Scenario::Shutdown: return "idle, fuel off, run-down to silence";
    case Scenario::Tour: return "start, run-up and shutdown in one take";
    case Scenario::Flyby: return "one low pass overhead";
  }
  return "";
}

std::optional<Scenario> parseScenario(const std::string& name) {
  for (Scenario s : kScenarios)
    if (name == scenarioName(s)) return s;
  return std::nullopt;
}

namespace {

struct Cue {
  double at;  // seconds
  std::function<void(Scene&)> act;
};

struct Script {
  std::vector<Cue> cues;
  double length = 0.0;

  void cue(double after, std::function<void(Scene&)> act) {
    length += after;
    cues.push_back({length, std::move(act)});
  }
  void hold(double seconds) { length += seconds; }
};

void addRunUp(Script& script, const Aircraft& aircraft, double throttle) {
  script.cue(4.0, [=](Scene& s) { s.setThrottle(0.45 * throttle); });
  // A big fan needs time to get anywhere, and is set in two steps for real.
  const double patience = 1.6 * std::max(0.0, aircraft.spoolSeconds - 5.0);
  script.cue(5.0 + patience, [=](Scene& s) { s.setThrottle(throttle); });
  if (!aircraft.special.empty()) {
    const bool blip = aircraft.special == "blip switch";
    script.hold(blip ? 2.0 : 6.0);
    for (int i = 0; i < (blip ? 4 : 1); ++i) {
      script.cue(blip ? 1.1 : 0.0, [](Scene& s) { s.setSpecial(true); });
      script.cue(blip ? 0.8 : 6.0, [](Scene& s) { s.setSpecial(false); });
    }
  }
  script.cue((aircraft.special.empty() ? 11.0 : 2.0) + patience, [](Scene& s) { s.setThrottle(0.0); });
  script.hold(8.0 + patience);
}

}  // namespace

std::vector<StereoFrame> perform(const Aircraft& aircraft, const Performance& p) {
  SceneOptions options = p.scene;
  if (p.scenario == Scenario::Flyby) options.view = View::Flyby;
  else if (options.view == View::Flyby) options.view = View::Ramp;

  Scene scene(aircraft, options);
  if (p.solo)
    for (int k = 0; k < kStemCount; ++k)
      if (k != static_cast<int>(*p.solo)) scene.setStemGain(static_cast<Stem>(k), 0.0);

  const double full = p.throttle >= 0.0 ? p.throttle : 1.0;
  const double allStarted = aircraft.startSeconds * (1.0 + 0.45 * static_cast<double>(aircraft.mounts.size() - 1));
  const bool reheat = aircraft.hasReheat();
  const double rundown = std::min(110.0, 1.6 * aircraft.startSeconds + 20.0);  // at most, see below
  Script script;
  switch (p.scenario) {
    case Scenario::Steady:
      scene.settle(std::max(0.0, p.throttle));
      script.hold(10.0);
      break;
    case Scenario::Start:
      script.cue(0.5, [](Scene& s) { s.start(); });
      script.hold(allStarted + 6.0);
      break;
    case Scenario::Mistimed:
      script.cue(0.5, [](Scene& s) { s.setFuel(0, true), s.setStarter(0, true); });
      script.cue(4.0 + 0.25 * aircraft.startSeconds, [](Scene& s) { s.setFuel(0, false), s.setStarter(0, true); });
      script.cue(2.0 + 0.2 * aircraft.startSeconds, [](Scene& s) { s.startOne(0); });
      script.hold(1.5 * aircraft.startSeconds + 6.0);
      break;
    case Scenario::RunUp:
      scene.settle(0.0);
      addRunUp(script, aircraft, full);
      break;
    case Scenario::Shutdown:
      scene.settle(0.0);
      script.cue(3.0, [](Scene& s) { s.stop(); });
      script.hold(rundown);
      break;
    case Scenario::Tour:
      script.cue(0.5, [](Scene& s) { s.start(); });
      script.hold(allStarted + 2.0);
      addRunUp(script, aircraft, full);
      script.cue(0.0, [](Scene& s) { s.stop(); });
      script.hold(rundown);
      break;
    case Scenario::Flyby:
      scene.setSpecial(reheat);
      scene.settle(p.throttle >= 0.0 ? p.throttle : aircraft.flybyThrottle);
      script.hold(scene.passSeconds());
      break;
  }

  const double seconds = p.seconds > 0.0 ? p.seconds : script.length;
  std::vector<StereoFrame> audio(static_cast<std::size_t>(seconds * kSampleRate));
  std::size_t next = 0;
  // Nobody waits for more once the engines have done what was asked of them.
  const bool stops = p.seconds <= 0.0 && (p.scenario == Scenario::Shutdown || p.scenario == Scenario::Tour);
  bool endsEarly = stops || (p.seconds <= 0.0 && p.scenario == Scenario::Mistimed);
  const auto done = [&] {
    for (std::size_t i = 0; i < scene.engineCount(); ++i)
      if (const Telemetry t = scene.telemetry(i); stops ? t.phase != Phase::Off : t.automatic) return false;
    return true;
  };
  for (std::size_t at = 0; at < audio.size(); at += kBlock) {
    while (next < script.cues.size() && static_cast<double>(at) * kDt >= script.cues[next].at) script.cues[next++].act(scene);
    scene.render(std::span(audio).subspan(at, std::min<std::size_t>(kBlock, audio.size() - at)));
    if (endsEarly && next == script.cues.size() && done()) {
      const double more = std::max(stops ? 1.5 : 8.0, 0.5 + scene.distance() / kSoundSpeed);  // the last of it has to arrive
      audio.resize(std::min(audio.size(), at + static_cast<std::size_t>(more * kSampleRate)));
      endsEarly = false;
    }
  }

  // A recording that never gets loud is made with the gain turned up.
  const double loudest = std::max(1e-6, loudestMoment(audio, 1.0));
  const double reference = loudest * std::pow(std::max(1.0, referenceLevel(aircraft, options) / loudest), 0.25);
  Output output(reference, Output::ratioFor(options.view));
  output.process(audio);
  if (stops) {  // a core may turn on for long after the last of it is heard
    const std::size_t tenth = static_cast<std::size_t>(0.1 * kSampleRate);
    std::size_t end = audio.size();
    while (end > tenth && loudestMoment(std::span(audio).subspan(end - tenth, tenth), 0.1) < 0.001) end -= tenth;
    audio.resize(std::min(audio.size(), end + 25 * tenth));
  }
  const auto fade = [&](double length, bool out) {
    const std::size_t n = std::min<std::size_t>(audio.size() / 4, static_cast<std::size_t>(length * kSampleRate));
    for (std::size_t i = 0; i < n; ++i) {
      const double g = static_cast<double>(i) / static_cast<double>(n);
      StereoFrame& f = audio[out ? audio.size() - 1 - i : i];
      f.left *= g, f.right *= g;
    }
  };
  fade(0.25, false);
  fade(stops ? 2.0 : 0.25, true);
  return audio;
}

}  // namespace aero
