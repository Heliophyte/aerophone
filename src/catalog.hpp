// The aircraft on offer.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "engine.hpp"

namespace aero {

struct Fact {
  std::string label;
  std::string value;
};

// How this engine is started, in the names its own cockpit uses.
struct StartGuide {
  std::string starter;    // the control that turns it
  std::string fuel;       // the control whose timing matters
  std::string waitFor;    // its moment: "25 % N2"; empty if there is nothing to wait for
  std::string note;       // for someone who has never started one: when to move it
  std::string inReality;  // who or what does this on the real aircraft
  bool fuelFirst = false; // the fuel control moves before the starter
  std::string why = {};   // why to wait, and for which mark
  std::string lamp = "fuel";  // what the second control switches, where that is not fuel
  bool cylinders = false;     // it fires, where a turbine burns
  bool wideOpen = false;      // flooded, the real one is cleared with the throttle wide open
};

struct Aircraft {
  std::string id;           // command-line name
  std::string name;         // "Supermarine Spitfire Mk IX"
  std::string engine;       // "Rolls-Royce Merlin 66"
  std::string family;       // section heading in listings
  std::string description;  // what to listen for
  std::string special = {};  // name of the extra control, empty if none
  bool hasReheat() const { return !special.empty() && special != "blip switch"; }
  std::vector<Vec3> mounts = {};  // engine positions, m: x forward, y left, z above ground
  bool leftRight = false;         // its crews say left and right engine, not 1 and 2

  double flybySpeed = 60.0;    // m/s
  double flybyHeight = 60.0;   // m
  double flybyOffset = 30.0;   // m sideways from the listener
  double flybyThrottle = 0.8;
  double rampDistance = 12.0;  // m
  double rampBearing = 50.0;   // degrees off the nose
  double sourceSize = 0.0;     // m across: fan, propeller disc or jet plume, whichever is loudest
  Vec3 cockpit{-2.0, 0.0, 2.0};
  double cockpitIsolationDb = 18.0;
  double startSeconds = 10.0;  // from switch-on to a stable idle
  double spoolSeconds = 1.0;   // how lazily it follows the lever

  std::vector<Fact> facts = {};
  StartGuide start = {};
  std::function<std::unique_ptr<Engine>(std::uint64_t seed)> makeEngine = {};
};

const std::vector<Aircraft>& catalog();
const Aircraft* findAircraft(const std::string& id);  // exact id or unique prefix; nullptr otherwise

}  // namespace aero
