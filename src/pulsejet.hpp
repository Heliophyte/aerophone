// Valved pulsejet, the engine of the V-1.
//
// Nothing here sets the pitch. A chamber with one-way flaps, a charge that
// lights when the pressure wave comes home, and a hot tail pipe are enough: the
// model finds its own limit cycle within a couple of hertz of the real thing.
#pragma once

#include <memory>

#include "engine.hpp"

namespace aero {

struct PulsejetSpec {
  double chamberVolume = 0.27;   // m^3, including the transition cone
  double pipeLength = 2.8;       // m, acoustic length of the tail pipe
  double pipeDiameter = 0.384;   // m
  double valveArea = 0.10;       // m^2, all flaps open
  double chargeHeat = 1.9e6;     // J per kg of fresh mixture at full fuel
  double pumpedFor = 0.15;       // kg of fresh charge the fuel flow suffices for
  double gasTemperature = 1000;  // K in the tail pipe
};

std::unique_ptr<Engine> makePulsejet(const PulsejetSpec& spec, std::uint64_t seed);

}  // namespace aero
