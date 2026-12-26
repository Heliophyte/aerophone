// Scripted performances for offline rendering.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "scene.hpp"

namespace aero {

enum class Scenario { Steady, Start, Mistimed, RunUp, Shutdown, Tour, Flyby };
const char* scenarioName(Scenario scenario);
const char* scenarioDescription(Scenario scenario);
std::optional<Scenario> parseScenario(const std::string& name);
inline constexpr Scenario kScenarios[] = {Scenario::Steady, Scenario::Start, Scenario::Mistimed, Scenario::RunUp, Scenario::Shutdown, Scenario::Tour, Scenario::Flyby};

struct Performance {
  Scenario scenario = Scenario::Tour;
  SceneOptions scene;
  double throttle = -1.0;  // < 0 = whatever suits the scenario
  double seconds = 0.0;    // 0 = as long as it takes
  std::optional<Stem> solo;
};

std::vector<StereoFrame> perform(const Aircraft& aircraft, const Performance& performance);

}  // namespace aero
