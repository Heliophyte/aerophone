// Helicopters: a turboshaft engine turning a main and a tail rotor.
//
// The rotors reuse the propeller model with their axes pointing up and
// sideways. On top of it come the two sounds that make a helicopter a
// helicopter: blade-vortex interaction (each blade slicing the tip vortex of
// the one before: "wop") and high-speed impulsive noise from the advancing tip.
#pragma once

#include <memory>

#include "engine.hpp"
#include "propeller.hpp"
#include "turbine.hpp"

namespace aero {

struct HelicopterSpec {
  TurbineSpec turbine;       // turbine.shaftRpm is the main rotor speed
  PropellerSpec mainRotor;
  PropellerSpec tailRotor;
  double liftNewtons = 40e3;
  double rotorPower = 820e3;  // W
  double tailGearRatio = 5.1;  // tail rotor turns per main rotor turn
  double slapDb = 147;         // peak level of a hard blade-vortex slap at 1 m
  double gearboxOrder = 119;   // mesh cycles per main rotor revolution
  double gearboxDb = 96;
};

std::unique_ptr<Engine> makeHelicopter(const HelicopterSpec& spec, std::uint64_t seed);

}  // namespace aero
