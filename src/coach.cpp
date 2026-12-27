#include "coach.hpp"

namespace aero {
namespace {

Advised watchCrew(const Telemetry& engine, const StartGuide& guide) {
  switch (engine.advice) {
    case Advice::Wait: return {std::string("The crew has it. ") + (engine.starter ? "Starter in, waiting for " : "Waiting for ") + guide.waitFor + "."};
    case Advice::FuelNow: return {"The crew has it. Fast enough for fuel, but it motors a while longer."};
    case Advice::Lighting: return {guide.cylinders ? "The crew has it. Waiting for it to fire." : "The crew has it. Fuel on, waiting for a flame."};
    case Advice::Climbing: return {std::string("The crew has it. It ") + (guide.cylinders ? "fires" : "burns") + ", and climbs to idle."};
    case Advice::Purge: return {"The crew has it. Blowing out heat and old fuel first."};
    case Advice::Rest: return {"The crew has it. This engine's turn is coming."};
    case Advice::NoSparks: return {"The crew is stuck: the blip switch cuts the sparks.  x: let it go.", Advised::Alarm, 'x'};
    default: return {"The crew has it."};
  }
}

}  // namespace

Advised coach(const Telemetry& engine, const StartGuide& guide) {
  if (engine.automatic && engine.phase != Phase::Running) return watchCrew(engine, guide);
  const auto press = [](const char* when, char key, const std::string& what) { return Advised{std::string(when) + (key == ' ' ? " space: " : " f: ") + what, Advised::Act, key}; };
  const auto alarm = [](char key, const std::string& what) { return Advised{what, Advised::Alarm, key}; };
  const bool starter = engine.starter, fuel = engine.fuel;
  switch (engine.advice) {
    case Advice::Rest: return press("Press", ' ', guide.starter);
    case Advice::Wait: return {"Wait for " + guide.waitFor + guide.why + "."};
    case Advice::FuelNow: return press("NOW press", 'f', guide.fuel);
    case Advice::StarterNow: return press("NOW press", ' ', guide.starter);
    case Advice::Lighting:
      if (guide.cylinders) return {"It is on. Waiting for it to fire."};
      return {engine.early ? "That was early. Waiting for a flame, in too little air." : "It is on. Waiting for a flame."};
    case Advice::NoLight: return alarm('f', "No light.  f: fuel off, and let the starter blow it dry.");
    case Advice::Climbing:
      if (guide.cylinders) return {starter ? "It fires. The other cylinders join in one by one." : "It fires, and climbs to idle by itself."};
      return {starter ? "It burns. Leave the starter in, it still needs the help." : "It burns, the starter is out. It climbs to idle by itself."};
    case Advice::Hot:
      if (fuel) return alarm('f', std::string(engine.early ? "TOO HOT: fuel too soon, too little air.  f: fuel off" : "TOO HOT!  f: fuel off") + (starter ? ", starter stays in." : "."));
      return press("Still hot.  Press", ' ', "the starter blows cool air through it");
    case Advice::Coasting: return {"Still hot. Let it slow down; then the starter can blow it cool."};
    case Advice::StarterOut: return alarm('f', "The starter went out too soon.  f: fuel off, then start afresh.");
    case Advice::Hung: return alarm('f', std::string("HUNG: ") + (engine.early ? "the fuel came too soon." : "too slow to carry itself.") + "  f: fuel off, then start afresh.");
    case Advice::Purge: return {engine.early ? "The fuel came too soon. Blowing out heat and fuel; then try again." : "Blowing out heat and unburnt fuel. Wait before you try again."};
    case Advice::Flooded:
      if (fuel) return alarm('f', "FLOODED: too much fuel, too soon.  f: fuel off.");
      if (starter) return alarm(0, std::string("Flooded. Turn it until it clears.") + (guide.wideOpen ? " The real one wants full throttle." : ""));
      return alarm(' ', "Flooded.  space: crank with the fuel off until it clears.");
    case Advice::Starved:
      if (starter) return alarm(' ', "It has burnt its prime.  space: let go of the starter.");
      return alarm(' ', "It burnt its prime and died.  space: again, and quicker on the fuel.");
    case Advice::KickedBack:
      if (fuel) return alarm('f', "It kicked back: sparks too soon.  f: off again first.");
      return alarm(' ', "It kicked back: sparks too soon.  space: again, and wait longer.");
    case Advice::NoStarter: return alarm('f', "Nothing turns the engine.  f: off again, the starter comes first.");
    case Advice::NoSparks: return alarm('x', "The blip switch cuts the sparks.  x: let it go.");
    case Advice::Idle: return {"Running.  f shuts it down."};
    case Advice::None: break;
  }
  return {engine.phase == Phase::Stopping ? "Running down." : "Stand by."};
}

}  // namespace aero
