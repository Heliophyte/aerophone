// Talks someone through a start, one line at a time.
#pragma once

#include <string>

#include "catalog.hpp"

namespace aero {

struct Advised {
  std::string text;
  enum Tone { Calm, Act, Alarm } tone = Calm;
  char key = 0;  // the one to press now: space for the starter, f for the fuel, x for the extra control, 0 = hands off
};

Advised coach(const Telemetry& engine, const StartGuide& guide);

}  // namespace aero
