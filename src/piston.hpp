// Piston engines, simulated rather than sampled.
//
// Every cylinder is integrated at audio rate: slider-crank volume, valve flow
// through a compressible orifice (choked at blow-down), Wiebe heat release and
// wall losses. Exhaust gas leaves through one-dimensional waveguides laid out
// like the real plumbing, and the gas torque turns the crank against propeller
// load, friction and starter. Nothing downstream is told what an engine should
// sound like: the lope at idle, the cough of a cold start and the kick-back
// when it stops all fall out of the cylinder pressures.
#pragma once

#include <memory>
#include <vector>

#include "engine.hpp"
#include "propeller.hpp"

namespace aero {

struct PipeSection {
  double length = 0.5;     // m
  double diameter = 0.06;  // m
};

struct ExhaustOutlet {
  int side = 0;                     // +1 left, -1 right, 0 centreline
  std::vector<PipeSection> tail{};  // after the collector; empty for a bare stub
  Vec3 position{};                  // m from the middle of the engine
};

struct CylinderSpec {
  double firingAngle = 0.0;  // crank degrees, 0..720
  int outlet = 0;            // index into PistonSpec::outlets
  double runner = 0.4;       // m, exhaust valve to collector (or open air)
};

// One point of the power-lever schedule. Between idle and full power a
// constant-speed propeller changes load at nearly constant rpm.
struct LeverPoint {
  double lever = 0.0;
  double rpm = 0.0;
  double load = 1.0;  // propeller torque coefficient relative to rated
};

enum class StarterKind { Electric, Cartridge, HandSwing };

// The control whose timing matters in a start, and its moment. The cockpit calls
// it "fuel", though on some engines it is a switch for the sparks.
enum class FuelMoment {
  WhenFiring,      // the mixture lever stays at cut-off until it fires on the prime
  BeforeCranking,  // two seconds of electric priming, then the starter
  AfterBlades,     // the magnetos, once a few blades have gone by
  Anytime,         // ignition switches: the electronics wait for enough speed
};

struct PistonSpec {
  std::vector<CylinderSpec> cylinders;
  std::vector<ExhaustOutlet> outlets;
  double bore = 0.13;             // m
  double stroke = 0.111;          // m
  double rodRatio = 3.6;          // connecting rod length / crank radius
  double compression = 8.5;
  double runnerDiameter = 0.045;  // m
  double exhaustOpens = 118;      // crank degrees after firing top dead centre
  double exhaustCloses = 385;
  double intakeOpens = 340;
  double intakeCloses = 600;

  double ratedPower = 134e3;  // W
  double probeAtPower = 0.82;  // of the absolute gas temperature, what an EGT probe reads at full power
  double maxManifold = 0.98;  // bar absolute the induction system can deliver
  double intakeTuning = 0.0;  // fraction that tuned intake runners add at the valve, rated speed
  std::vector<LeverPoint> schedule;
  double staticLoad = 1.0;    // extra torque a fixed-pitch propeller absorbs standing still
  double inertia = 1.6;       // kg m^2 seen at the crank, propeller included
  double roughness = 0.12;    // cycle-to-cycle scatter of combustion at idle

  double propRatio = 1.0;  // propeller rpm / crank rpm
  PropellerSpec propeller;

  StarterKind starter = StarterKind::Electric;
  FuelMoment fuelMoment = FuelMoment::WhenFiring;
  double standingFlow = 0.25; // fuel that pump or pressure pushes into a resting engine, 1 = what idling needs
  double wakeSeconds = 2.2;   // from the first cylinder firing to the last
  double sparkRpm = 0;        // no spark below this crank speed
  double crankingRpm = 160;
  double starterTeeth = 149;       // gear teeth met per crank turn: a ring gear, or a motor geared down inside its housing
  double starterLevel = 0.45;      // Pa at 1 m
  double catchSeconds = 1.2;  // cranking time before the first cylinder fires

  double superchargerRatio = 0.0;  // impeller rpm / crank rpm, 0 = none
  int superchargerVanes = 16;
  double superchargerLevel = 1.0;
  double superchargerDrive = 0.0;  // crank power the blower takes at rated speed, fraction of rated power
  int reductionTeeth = 0;  // crank pinion teeth of the propeller gearbox, 0 = none

  double exhaustLevel = 1.0;     // trims; 1 = the physics as computed
  double turbulence = 1.0;
  double mechanicalLevel = 1.0;
  double intakeLevel = 1.0;
  double afterfire = 0.0;        // tendency to pop on a closed throttle
  double afterburn = 0.0;        // Pa at 1 m, rich exhaust finishing its burn where the pipe ends
  bool rotary = false;           // crankcase spins with the propeller
};

std::unique_ptr<Engine> makePistonEngine(const PistonSpec& spec, std::uint64_t seed);

}  // namespace aero
