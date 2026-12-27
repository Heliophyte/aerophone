// Every aircraft, as numbers. Speeds, blade counts, gear ratios, firing orders
// and dimensions are published figures wherever one could be found.
// docs/ENGINES.md is the authority on which are sourced, from where, and which
// are estimates.
#include "catalog.hpp"

#include <cstdio>

#include "helicopter.hpp"
#include "piston.hpp"
#include "pulsejet.hpp"
#include "turbine.hpp"

namespace aero {
namespace {

constexpr double inch(double v) { return v * 0.0254; }
constexpr double hp(double v) { return v * 745.7; }

// ------------------------------------------------------------ piston engines

PistonSpec lycomingIO360() {
  PistonSpec s;
  // Fires 1-3-2-4. Four risers of unequal length into one muffler (lengths est.).
  s.cylinders = {{0, 0, 0.45}, {360, 0, 0.45}, {180, 0, 0.60}, {540, 0, 0.60}};
  s.outlets = {{0, {{0.10, 0.060}, {0.45, 0.120}, {0.45, 0.055}}}};
  s.bore = 0.1302, s.stroke = 0.1111, s.compression = 8.5;
  s.runnerDiameter = 0.044;
  s.exhaustOpens = 110, s.exhaustCloses = 370;
  s.ratedPower = hp(180), s.intakeTuning = 0.10;
  s.schedule = {{0.0, 700, 1.0}, {1.0, 2700, 1.0}}, s.staticLoad = 1.30;
  s.inertia = 1.5, s.roughness = 0.16;
  s.propeller = {.blades = 2, .diameter = inch(76), .chord = 0.145, .thickness = 0.10, .mismatch = 0.015, .inflowDistortion = 0.12};
  s.crankingRpm = 170, s.catchSeconds = 0.9, s.standingFlow = 0.55;
  return s;
}

PistonSpec rotax912() {
  PistonSpec s;
  // Fires 1-4-2-3 into one transverse muffler.
  s.cylinders = {{0, 0, 0.45}, {360, 0, 0.55}, {540, 0, 0.60}, {180, 0, 0.42}};
  s.outlets = {{0, {{0.08, 0.040}, {0.40, 0.130}, {0.30, 0.040}}}};
  s.bore = 0.084, s.stroke = 0.061, s.compression = 10.8;
  s.runnerDiameter = 0.029;
  s.exhaustOpens = 115, s.exhaustCloses = 375;
  s.ratedPower = 73.5e3, s.intakeTuning = 0.12, s.probeAtPower = 0.91;
  s.schedule = {{0.0, 1600, 1.0}, {1.0, 5800, 1.0}}, s.staticLoad = 1.15;
  s.inertia = 0.11, s.roughness = 0.10;
  s.propRatio = 21.0 / 51.0;
  s.propeller = {.blades = 3, .diameter = 1.70, .chord = 0.11, .thickness = 0.11, .mismatch = 0.01};
  s.reductionTeeth = 21;
  s.fuelMoment = FuelMoment::Anytime, s.sparkRpm = 220, s.crankingRpm = 320;
  s.mechanicalLevel = 0.7;
  return s;
}

PistonSpec continentalIO550() {
  PistonSpec s;
  // Fires 1-6-3-2-5-4; odd cylinders right, even left, a muffler per bank.
  s.cylinders = {{0, 0, 0.30}, {360, 1, 0.30}, {240, 0, 0.45}, {600, 1, 0.45}, {480, 0, 0.60}, {120, 1, 0.60}};
  const std::vector<PipeSection> tail = {{0.10, 0.060}, {0.50, 0.130}, {0.50, 0.057}};
  s.outlets = {{-1, tail, {-0.2, -0.35, -0.4}}, {1, tail, {-0.2, 0.35, -0.4}}};
  s.bore = inch(5.25), s.stroke = inch(4.25), s.compression = 8.5;
  s.runnerDiameter = 0.045;
  s.exhaustOpens = 115, s.exhaustCloses = 375;
  s.ratedPower = hp(310), s.intakeTuning = 0.15;
  s.schedule = {{0.0, 650, 0.8}, {0.45, 1900, 0.8}, {0.7, 2500, 0.75}, {1.0, 2700, 1.0}};
  s.inertia = 2.4, s.roughness = 0.13;
  s.propeller = {.blades = 3, .diameter = inch(78), .chord = 0.15, .thickness = 0.09, .mismatch = 0.012, .inflowDistortion = 0.12};
  s.fuelMoment = FuelMoment::BeforeCranking, s.crankingRpm = 130, s.catchSeconds = 1.2;
  return s;
}

PistonSpec waspJunior() {
  PistonSpec s;
  // Fires 1-3-5-7-9-2-4-6-8 into a collector ring with one stack low on the
  // right. The path to the stack differs for every cylinder, which is what
  // turns nine even pulses into a gallop.
  const std::array<double, 9> path = {1.50, 1.15, 0.80, 0.45, 0.20, 0.35, 0.65, 1.00, 1.35};
  for (int i = 0; i < 9; ++i) s.cylinders.push_back({std::fmod(i * 40.0 + (i % 2 == 0 ? 0.0 : 360.0), 720.0), 0, 0.20 + path[static_cast<std::size_t>(i)]});
  s.outlets = {{-1, {{0.80, 0.115}}}};
  s.bore = inch(5.1875), s.stroke = inch(5.1875), s.compression = 6.0;
  s.runnerDiameter = 0.062;
  s.exhaustOpens = 109, s.exhaustCloses = 391, s.intakeOpens = 334, s.intakeCloses = 604;
  s.ratedPower = hp(450), s.maxManifold = 1.27;
  s.schedule = {{0.0, 550, 0.7}, {0.45, 1700, 0.7}, {0.7, 2000, 0.75}, {1.0, 2300, 1.0}};
  s.inertia = 9.0, s.roughness = 0.30;
  s.propeller = {.blades = 2, .diameter = inch(102), .chord = 0.20, .thickness = 0.08, .mismatch = 0.015};
  s.fuelMoment = FuelMoment::AfterBlades, s.crankingRpm = 75;
  s.starterTeeth = 900, s.starterLevel = 0.5;
  s.superchargerRatio = 10.0, s.superchargerVanes = 16, s.superchargerLevel = 0.5, s.superchargerDrive = 0.06;
  s.afterfire = 0.10, s.afterburn = 25.0;
  return s;
}

PistonSpec doubleWasp() {
  PistonSpec s;
  // Fires 1-12-5-16-9-2-13-6-17-10-3-14-7-18-11-4-15-8. Neighbouring
  // cylinders share six ejector stacks, three each (grouping est.).
  const std::array<int, 18> order = {1, 12, 5, 16, 9, 2, 13, 6, 17, 10, 3, 14, 7, 18, 11, 4, 15, 8};
  s.cylinders.resize(18);
  const std::array<double, 3> runner = {0.40, 0.60, 0.90};
  for (int i = 0; i < 18; ++i) {
    const int cylinder = order[static_cast<std::size_t>(i)] - 1;
    s.cylinders[static_cast<std::size_t>(cylinder)] = {i * 40.0, cylinder / 3, runner[static_cast<std::size_t>(cylinder % 3)]};
  }
  for (int i = 0; i < 6; ++i) {
    const double side = i < 3 ? -1.0 : 1.0;
    s.outlets.push_back({static_cast<int>(side), {{0.40, 0.100}}, {-0.6, 0.6 * side, -0.3 + 0.25 * (i % 3)}});
  }
  s.bore = inch(5.75), s.stroke = inch(6.0), s.compression = 6.65;
  s.runnerDiameter = 0.066;
  s.exhaustOpens = 110, s.exhaustCloses = 385;
  s.ratedPower = hp(2000), s.maxManifold = 1.83;
  s.schedule = {{0.0, 750, 0.5}, {0.4, 1800, 0.6}, {0.7, 2300, 0.75}, {1.0, 2700, 1.0}};
  s.inertia = 16.0, s.roughness = 0.25;
  s.propRatio = 0.5;
  s.propeller = {.blades = 3, .diameter = inch(160), .chord = 0.36, .thickness = 0.07, .mismatch = 0.012};
  s.starter = StarterKind::Cartridge, s.crankingRpm = 90, s.catchSeconds = 0.8, s.standingFlow = 0.6;
  s.superchargerRatio = 7.6, s.superchargerVanes = 16, s.superchargerLevel = 0.9, s.superchargerDrive = 0.18;
  s.reductionTeeth = 36;
  s.afterfire = 0.18, s.afterburn = 25.0;
  return s;
}

PistonSpec merlin(double diameter, double gear, double blowerRatio, double powerHp, double boostBar) {
  PistonSpec s;
  // Fires 1A-6B-4A-3B-2A-5B-6A-1B-3A-4B-5A-2B from twelve open ejector stubs,
  // six a side. The reduction gear holds the four-blade propeller just off
  // order two, so its third harmonic sits just off exhaust order six (or its
  // ninth off eighteen) and the two grind against each other: the growl.
  const std::array<int, 12> order = {0, 11, 3, 8, 1, 10, 5, 6, 2, 9, 4, 7};  // 0-5 = 1A-6A, 6-11 = 1B-6B
  s.cylinders.resize(12);
  for (int i = 0; i < 12; ++i) {
    const int cylinder = order[static_cast<std::size_t>(i)];
    s.cylinders[static_cast<std::size_t>(cylinder)] = {i * 60.0, cylinder, 0.30};
  }
  for (int i = 0; i < 12; ++i) {
    const double side = i < 6 ? -1.0 : 1.0;  // A bank is on the right
    s.outlets.push_back({static_cast<int>(side), {}, {(2.5 - i % 6) * 0.154, 0.38 * side, 0.1}});
  }
  s.bore = inch(5.4), s.stroke = inch(6.0), s.compression = 6.0;
  s.runnerDiameter = 0.055;
  s.exhaustOpens = 108, s.exhaustCloses = 372, s.intakeOpens = 329, s.intakeCloses = 592;
  s.ratedPower = hp(powerHp), s.maxManifold = boostBar;
  s.schedule = {{0.0, 670, 0.45}, {0.35, 1800, 0.55}, {0.65, 2400, 0.70}, {0.85, 2850, 0.80}, {1.0, 3000, 1.0}};
  s.inertia = 9.0, s.roughness = 0.24;
  s.propRatio = gear;
  s.propeller = {.blades = 4, .diameter = diameter, .chord = 0.27, .thickness = 0.07, .mismatch = 0.012};
  s.reductionTeeth = static_cast<int>(std::lround(gear * 48.0)) == 23 ? 23 : 21;
  s.crankingRpm = 75, s.catchSeconds = 1.6;
  s.starterTeeth = 640, s.starterLevel = 0.4;
  s.superchargerRatio = blowerRatio, s.superchargerVanes = 16, s.superchargerDrive = 0.13;
  s.afterfire = 0.35, s.afterburn = 8.0;
  return s;
}

PistonSpec gnome() {
  PistonSpec s;
  // Nine cylinders spinning with the propeller, each breathing straight into
  // the slipstream through one valve in its head. No exhaust pipes at all.
  for (int i = 0; i < 9; ++i) {
    s.cylinders.push_back({std::fmod(i * 40.0 + (i % 2 == 0 ? 0.0 : 360.0), 720.0), i, 0.15});
    s.outlets.push_back({0, {}});
  }
  s.bore = 0.115, s.stroke = 0.170, s.compression = 5.45;
  s.runnerDiameter = 0.058;
  s.exhaustOpens = 100, s.exhaustCloses = 410, s.intakeOpens = 400, s.intakeCloses = 610;
  s.ratedPower = hp(160);
  s.schedule = {{0.0, 650, 0.8}, {1.0, 1350, 0.8}}, s.staticLoad = 1.15;
  s.inertia = 22.0, s.roughness = 0.35;
  s.propeller = {.blades = 2, .diameter = 2.5, .chord = 0.20, .thickness = 0.11, .mismatch = 0.02};
  s.starter = StarterKind::HandSwing, s.crankingRpm = 60, s.catchSeconds = 1.0, s.wakeSeconds = 0.9, s.standingFlow = 0.6;
  s.rotary = true;
  s.afterfire = 0.30, s.afterburn = 10.0;
  s.mechanicalLevel = 1.6;
  return s;
}

// ----------------------------------------------------------- turbine engines
//
// Combustor cycles, most jet velocities and most blade counts behind the fan
// are estimates; spool speeds, fan blades, diameters and thrust are mostly not.

constexpr Spool Low = Spool::Low, Mid = Spool::Mid, High = Spool::High, Shaft = Spool::Shaft;
constexpr Facing Rearward = Facing::Rearward, AllRound = Facing::AllRound;

TurbineSpec cfm56() {
  TurbineSpec s;
  s.lowRpm = 5175, s.highRpm = 14460;
  s.line = {{0.0, 0.20, 0.595, 0.035}, {0.35, 0.50, 0.80, 0.22}, {0.65, 0.74, 0.90, 0.55}, {1.0, 0.98, 1.00, 1.0}};
  s.spoolSeconds = 6.0;
  s.fan = FanSpec{.blades = 24, .diameter = 1.549, .massFlow = 355, .temperatureRise = 49, .stators = 76, .spacing = 180, .lining = 5, .buzzLining = 3};
  s.tones = {{Low, 74, 108}, {Low, 78, 103}, {Low, 50, 98}, {Low, 98, 98},        // booster, and its beats with the fan
             {Low, 134, 115, Rearward, 0.006}, {Low, 150, 109, Rearward, 0.006},  // low-pressure turbine
             {High, 38, 107}, {High, 1, 90, AllRound}, {High, 2, 86, AllRound}};
  s.jets = {{0.70, 450, 820}, {1.20, 300, 330}}, s.underWing = true;
  s.core = {.airflow = 58, .inletTemperature = 780, .exitTemperature = 1650, .pressureRatio = 28, .turbineDrop = 900, .muffling = 5};
  s.start = {.fuelOn = 0.25, .motoring = 0.29, .fuelOnSeconds = 18, .idleSeconds = 34, .cutout = 0.56, .limit = 725, .peak = 540, .idle = 410, .full = 850};
  s.starterAirDb = 101, s.startGrowlDb = 104;
  s.rundownSeconds = 13;
  s.inletHissDb = 117;
  return s;
}

TurbineSpec ge90() {
  TurbineSpec s;
  s.lowRpm = 2355, s.highRpm = 9332;
  s.line = {{0.0, 0.21, 0.66, 0.03}, {0.35, 0.52, 0.86, 0.20}, {0.65, 0.80, 0.98, 0.55}, {1.0, 1.00, 1.10, 1.0}};
  s.spoolSeconds = 8.0;
  s.fan = FanSpec{.blades = 22, .diameter = 3.25, .massFlow = 1641, .temperatureRise = 45, .stators = 50, .spacing = 220, .lining = 5, .ingestionDb = 11};
  s.tones = {{Low, 80, 110}, {Low, 102, 101}, {Low, 58, 101}, {Low, 180, 117, Rearward, 0.006},
             {High, 28, 110}, {High, 1, 94, AllRound}, {High, 6, 92, AllRound}};  // the 28 is measured from a recording
  s.jets = {{1.20, 420, 800}, {2.60, 290, 330}}, s.underWing = true;
  s.core = {.airflow = 200, .inletTemperature = 880, .exitTemperature = 1800, .pressureRatio = 42, .turbineDrop = 1000, .muffling = 5};
  s.start = {.fuelOn = 0.22, .motoring = 0.26, .fuelOnSeconds = 22, .dwellSeconds = 18, .idleSeconds = 50, .cutout = 0.64, .limit = 750, .peak = 555, .idle = 420, .full = 960};
  s.starterAirDb = 102, s.fanLag = 1.0, s.startGrowlDb = 114;
  s.rundownSeconds = 20;
  s.inletHissDb = 119;
  return s;
}

// The biggest fan flying, with the fewest blades: sixteen.
TurbineSpec ge9x() {
  TurbineSpec s;
  s.lowRpm = 2355, s.highRpm = 9561;
  s.line = {{0.0, 0.20, 0.63, 0.03}, {0.35, 0.52, 0.84, 0.20}, {0.65, 0.78, 0.97, 0.55}, {1.0, 1.03, 1.12, 1.0}};
  s.spoolSeconds = 8.5;
  s.fan = FanSpec{.blades = 16, .diameter = 3.404, .massFlow = 1746, .temperatureRise = 38, .stators = 36, .spacing = 230, .lining = 8, .buzzLining = 2, .ingestionDb = 10};
  s.tones = {{Low, 70, 109}, {Low, 86, 100}, {Low, 54, 100}, {Low, 120, 115, Rearward, 0.006}, {High, 26, 109}, {High, 1, 94, AllRound}};
  s.jets = {{1.15, 390, 780}, {2.80, 269, 325}}, s.underWing = true;
  s.core = {.airflow = 160, .inletTemperature = 950, .exitTemperature = 1900, .pressureRatio = 55, .turbineDrop = 1100, .muffling = 5};
  s.start = {.fuelOn = 0.22, .motoring = 0.26, .fuelOnSeconds = 26, .dwellSeconds = 22, .lightSeconds = 4, .idleSeconds = 50, .cutout = 0.62, .limit = 750, .peak = 560, .idle = 430, .full = 980};
  s.starterAirDb = 102, s.fanLag = 1.0, s.startGrowlDb = 114;
  s.rundownSeconds = 22;
  s.inletHissDb = 119;
  return s;
}

// Three concentric shafts at three unrelated speeds, hence three whines.
TurbineSpec trent900() {
  TurbineSpec s;
  s.lowRpm = 2900, s.midRpm = 8300, s.highRpm = 12200;
  s.line = {{0.0, 0.205, 0.62, 0.03, 0, 0.50}, {0.35, 0.50, 0.82, 0.21, 0, 0.74}, {0.65, 0.73, 0.91, 0.55, 0, 0.88}, {1.0, 0.95, 0.97, 1.0, 0, 0.98}};
  s.spoolSeconds = 7.5;
  s.fan = FanSpec{.blades = 24, .diameter = 2.946, .massFlow = 1225, .temperatureRise = 40, .stators = 52, .spacing = 230, .lining = 7, .buzzLining = 12, .ingestionDb = 10};
  s.tones = {{Mid, 36, 111}, {High, 50, 106}, {Low, 110, 115, Rearward, 0.006},
             {Low, 1, 86, AllRound}, {Mid, 1, 92, AllRound}, {High, 1, 92, AllRound}};
  s.jets = {{1.05, 380, 780}, {2.40, 262, 325}}, s.underWing = true;
  s.core = {.airflow = 130, .inletTemperature = 880, .exitTemperature = 1800, .pressureRatio = 39, .turbineDrop = 1050, .muffling = 5};
  s.start = {.fuelOn = 0.25, .motoring = 0.29, .fuelOnSeconds = 20, .idleSeconds = 36, .cutout = 0.50, .limit = 700, .peak = 500, .idle = 370, .full = 800};
  s.starterAirDb = 102, s.startGrowlDb = 115;
  s.rundownSeconds = 20;
  s.inletHissDb = 119;
  return s;
}

TurbineSpec trentXwb() {
  TurbineSpec s;
  s.lowRpm = 2700, s.midRpm = 8200, s.highRpm = 12600;
  s.line = {{0.0, 0.20, 0.62, 0.03, 0, 0.50}, {0.35, 0.50, 0.82, 0.21, 0, 0.75}, {0.65, 0.74, 0.91, 0.55, 0, 0.89}, {1.0, 0.95, 0.98, 1.0, 0, 1.00}};
  s.spoolSeconds = 7.5;
  // 48 vanes against 22 blades: blade passing is cut off, its octave is not.
  s.fan = FanSpec{.blades = 22, .diameter = 2.997, .massFlow = 1280, .temperatureRise = 40, .stators = 48, .spacing = 240, .lining = 8, .buzzLining = 12, .ingestionDb = 10};
  s.tones = {{Mid, 34, 110}, {High, 50, 105}, {Low, 120, 114, Rearward, 0.006},
             {Low, 1, 86, AllRound}, {Mid, 1, 92, AllRound}, {High, 1, 92, AllRound}};
  s.jets = {{1.05, 407, 790}, {2.45, 281, 325}}, s.underWing = true;
  s.core = {.airflow = 124, .inletTemperature = 920, .exitTemperature = 1850, .pressureRatio = 48, .turbineDrop = 1080, .muffling = 5};
  s.start = {.fuelOn = 0.25, .motoring = 0.29, .fuelOnSeconds = 23, .idleSeconds = 36, .cutout = 0.50, .limit = 700, .peak = 500, .idle = 400, .full = 820};
  s.starterAirDb = 102, s.startGrowlDb = 115;
  s.rundownSeconds = 20;
  s.keepOutFrom = 0.67, s.keepOutTo = 0.797;  // fan flutter; certified ground limitation
  s.inletHissDb = 118;
  return s;
}

// 1980s big fan: many narrow blades, so an octave higher than its successors.
TurbineSpec cf6() {
  TurbineSpec s;
  s.lowRpm = 3280, s.highRpm = 9827;
  s.line = {{0.0, 0.225, 0.62, 0.035}, {0.35, 0.56, 0.84, 0.22}, {0.65, 0.82, 0.95, 0.55}, {1.0, 1.07, 1.06, 1.0}};
  s.spoolSeconds = 6.5;
  s.fan = FanSpec{.blades = 38, .diameter = 2.362, .massFlow = 800, .temperatureRise = 50, .stators = 80, .spacing = 200, .lining = 4, .buzzLining = 8, .ingestionDb = 8};
  s.tones = {{Low, 76, 111}, {Low, 114, 101}, {Low, 110, 116, Rearward, 0.006}, {Low, 88, 108, Rearward, 0.006},
             {High, 36, 109}, {High, 1, 92, AllRound}};
  s.jets = {{1.05, 442, 820}, {1.95, 305, 335}}, s.underWing = true;
  s.core = {.airflow = 130, .inletTemperature = 800, .exitTemperature = 1650, .pressureRatio = 31, .turbineDrop = 900, .muffling = 5};
  s.start = {.fuelOn = 0.20, .motoring = 0.24, .fuelOnSeconds = 18, .idleSeconds = 37, .cutout = 0.50, .limit = 750, .peak = 600, .idle = 420, .full = 880};
  s.starterAirDb = 102, s.startGrowlDb = 110;
  s.rundownSeconds = 17;
  s.inletHissDb = 119;
  return s;
}

// Few, wide blades with supersonic tips on a shaft turning about 70 times a
// second: the buzz-saw has teeth far enough apart to hear every one.
TurbineSpec rb211() {
  TurbineSpec s;
  s.lowRpm = 4500, s.midRpm = 7000, s.highRpm = 10611;
  s.line = {{0.0, 0.215, 0.56, 0.035, 0, 0.47}, {0.35, 0.52, 0.78, 0.22, 0, 0.72}, {0.65, 0.76, 0.87, 0.55, 0, 0.85}, {1.0, 0.95, 0.94, 1.0, 0, 0.94}};
  s.spoolSeconds = 6.5;
  s.fan = FanSpec{.blades = 22, .diameter = 1.882, .massFlow = 522, .temperatureRise = 52, .stators = 48, .spacing = 200, .lining = 6, .bladeScatter = 0.22, .buzzLining = -3, .ingestionDb = 8};
  s.tones = {{Mid, 40, 110}, {High, 62, 106}, {Low, 104, 114, Rearward, 0.006},
             {Low, 1, 88, AllRound}, {Mid, 1, 91, AllRound}, {High, 1, 91, AllRound}};
  s.jets = {{1.43, 340, 420}}, s.underWing = true;  // core and fan air leave together, well mixed
  s.core = {.airflow = 98, .inletTemperature = 760, .exitTemperature = 1550, .pressureRatio = 26, .turbineDrop = 850, .muffling = 5};
  s.inletHissDb = 117;
  s.start = {.fuelOn = 0.25, .motoring = 0.29, .fuelOnSeconds = 20, .idleSeconds = 36, .cutout = 0.50, .limit = 570, .peak = 450, .idle = 380, .full = 780};
  s.starterAirDb = 101, s.startGrowlDb = 108;
  s.rundownSeconds = 15;
  return s;
}

TurbineSpec genx() {
  TurbineSpec s;
  s.lowRpm = 2560, s.highRpm = 11377;
  s.line = {{0.0, 0.213, 0.62, 0.03}, {0.35, 0.51, 0.83, 0.20}, {0.65, 0.74, 0.94, 0.55}, {1.0, 0.95, 1.05, 1.0}};
  s.spoolSeconds = 7.5;
  s.fan = FanSpec{.blades = 18, .diameter = 2.822, .massFlow = 1161, .temperatureRise = 38, .stators = 40, .spacing = 230, .lining = 8, .buzzLining = 9, .ingestionDb = 10};
  s.tones = {{Low, 72, 109}, {Low, 90, 99}, {Low, 110, 114, Rearward, 0.006}, {High, 28, 109}, {High, 1, 93, AllRound}};
  s.jets = {{0.95, 385, 780}, {2.35, 265, 325}}, s.underWing = true;
  s.core = {.airflow = 115, .inletTemperature = 900, .exitTemperature = 1800, .pressureRatio = 44, .turbineDrop = 1050, .muffling = 5};
  // Starter-generators hold the core at 20-24 % to straighten a bowed rotor
  // before fuel goes on: a long electric whine with no air rushing behind it.
  s.start = {.fuelOn = 0.20, .motoring = 0.24, .fuelOnSeconds = 22, .dwellSeconds = 30, .lightSeconds = 4, .idleSeconds = 44, .cutout = 0.53, .limit = 750, .peak = 600, .idle = 420, .full = 950};
  s.starterOrders = {24, 48}, s.starterToneDb = 92, s.fanLag = 1.0, s.startGrowlDb = 112;
  s.rundownSeconds = 19;
  s.inletHissDb = 117;
  return s;
}

TurbineSpec jt8d() {
  TurbineSpec s;
  s.lowRpm = 8590, s.highRpm = 12250;
  s.line = {{0.0, 0.30, 0.57, 0.045}, {0.35, 0.58, 0.77, 0.24}, {0.65, 0.80, 0.89, 0.58}, {1.0, 1.00, 1.00, 1.0}};
  s.spoolSeconds = 6.5;
  // Inlet guide vanes close ahead of an unlined fan: a piercing siren.
  s.fan = FanSpec{.blades = 27, .diameter = 1.03, .massFlow = 146, .temperatureRise = 34, .spacing = 45, .lining = 0, .inletGuideVanes = true, .idleToneDb = -10};
  s.tones = {{Low, 48, 127}, {Low, 56, 127}, {Low, 66, 121}, {Low, 96, 114}, {Low, 112, 115}, {Low, 132, 112}, {Low, 62, 112}, {Low, 68, 112}, {High, 40, 112}, {Low, 56, 111, Facing::Forward, 0.0006, 40}, {Low, 72, 114, Rearward, 0.006}, {High, 1, 92, AllRound}, {Low, 1, 92, AllRound}};
  s.jets = {{0.75, 448, 560}};
  s.core = {.airflow = 72, .inletTemperature = 690, .exitTemperature = 1250, .pressureRatio = 16, .turbineDrop = 550};
  s.start = {.fuelOn = 0.20, .motoring = 0.25, .fuelOnSeconds = 13, .idleSeconds = 26, .cutout = 0.38, .limit = 350, .peak = 320, .idle = 310, .full = 560};
  s.starterAirDb = 101;
  s.rundownSeconds = 11;
  s.tailpipe = 3.0;
  return s;
}

TurbineSpec j79() {
  TurbineSpec s;
  s.lowRpm = 7460, s.highRpm = 0;  // one spool: every tone moves together
  s.line = {{0.0, 0.67, 0.67, 0.05}, {0.45, 0.83, 0.83, 0.22}, {0.70, 0.91, 0.91, 0.52}, {1.0, 1.0, 1.0, 1.0}};
  s.spoolSeconds = 3.5;
  s.fan = FanSpec{.blades = 21, .diameter = 0.76, .massFlow = 77, .temperatureRise = 25, .spacing = 40, .lining = 0, .bypassDuct = 0, .idleToneDb = -7};
  s.tones = {{Low, 32, 115}, {Low, 45, 112}, {Low, 53, 120}, {Low, 74, 116}, {Low, 77, 114}, {Low, 64, 107}, {Low, 98, 106}, {Low, 100, 108, Rearward, 0.010}};
  s.jets = {{0.55, 685, 900}};
  s.reheat = JetStream{0.80, 975, 1900};
  s.core = {.airflow = 77, .inletTemperature = 650, .exitTemperature = 1250, .pressureRatio = 13.5, .turbineDrop = 400};
  s.shockNoise = 0.8;
  s.howl = 1.0;
  s.start = {.fuelOn = 0.10, .motoring = 0.18, .fuelOnSeconds = 11, .lightSeconds = 4, .idleSeconds = 36, .cutout = 0.40, .limit = 800, .peak = 520, .idle = 300, .full = 590};
  s.auxiliaryDb = 108;
  s.tailpipe = 5.0;
  s.rundownSeconds = 9;
  return s;
}

TurbineSpec f110() {
  TurbineSpec s;
  s.lowRpm = 8700, s.highRpm = 14460;  // est.; 1400 ft/s published tip speed
  s.line = {{0.0, 0.38, 0.70, 0.05}, {0.40, 0.66, 0.85, 0.24}, {0.70, 0.86, 0.94, 0.58}, {1.0, 1.00, 1.00, 1.0}};
  s.spoolSeconds = 3.2;
  s.fan = FanSpec{.blades = 32, .diameter = 0.937, .massFlow = 122.5, .temperatureRise = 48, .spacing = 60, .lining = 0, .bypassDuct = 0, .idleToneDb = -7};
  s.tones = {{Low, 46, 112}, {High, 36, 110}, {Low, 32, 121, Facing::Forward, 0.0006, 36}, {Low, 46, 118, Facing::Forward, 0.0006, 36}, {Low, 78, 118}, {Low, 90, 108, Rearward, 0.010}};
  s.jets = {{0.65, 630, 880}};
  s.reheat = JetStream{0.85, 990, 2000};
  s.core = {.airflow = 70, .inletTemperature = 820, .exitTemperature = 1750, .pressureRatio = 30, .turbineDrop = 800};
  s.shockNoise = 0.8;
  s.start = {.fuelOn = 0.20, .motoring = 0.27, .fuelOnSeconds = 22, .idleSeconds = 34, .cutout = 0.55, .gauge = "FTIT", .limit = 935, .peak = 600, .idle = 500, .full = 900};
  s.auxiliaryDb = 110;  // the jet-fuel starter
  s.tailpipe = 5.0;
  s.rundownSeconds = 9;
  return s;
}

TurbineSpec olympus() {
  TurbineSpec s;
  s.lowRpm = 6500, s.highRpm = 8530;
  s.line = {{0.0, 0.30, 0.66, 0.04}, {0.40, 0.62, 0.82, 0.24}, {0.70, 0.85, 0.93, 0.58}, {1.0, 1.00, 1.00, 1.0}};
  s.spoolSeconds = 5.0;
  s.fan = FanSpec{.blades = 31, .diameter = 1.20, .massFlow = 191, .temperatureRise = 28, .spacing = 45, .lining = 0, .bypassDuct = 0};
  s.tones = {{Low, 42, 116}, {High, 50, 112}, {Low, 84, 110, Rearward, 0.010}};
  s.jets = {{0.88, 760, 950}};
  s.reheat = JetStream{0.95, 884, 1400};
  s.core = {.airflow = 191, .inletTemperature = 700, .exitTemperature = 1350, .pressureRatio = 15.5, .turbineDrop = 450};
  s.shockNoise = 0.6;
  s.start = {.fuelOn = 0.11, .motoring = 0.17, .fuelOnSeconds = 8, .idleSeconds = 42, .cutout = 0.25, .limit = 550, .peak = 380, .idle = 220, .full = 760};
  s.starterAirDb = 102;
  s.tailpipe = 4.0;
  s.rundownSeconds = 12;
  return s;
}

TurbineSpec pt6() {
  TurbineSpec s;
  s.lowRpm = 37500, s.highRpm = 37500;  // both columns follow the gas generator
  s.line = {{0.0, 0.65, 0.65, 0.07, 0.62}, {0.30, 0.76, 0.76, 0.30, 1.0}, {0.65, 0.90, 0.90, 0.62, 1.0}, {1.0, 1.00, 1.00, 1.0, 1.0}};
  s.spoolSeconds = 3.5;
  // 12 dB less than a bare compressor: it sits at the back of the engine, and its
  // whine has to turn round and come forward through the intake duct.
  s.tones = {{High, 16, 100}, {High, 1, 88, AllRound}, {High, 20, 90}, {Shaft, 180, 94, AllRound, 0.001}};
  s.jets = {{0.30, 190, 850}};
  s.core = {.airflow = 5.3, .inletTemperature = 640, .exitTemperature = 1250, .pressureRatio = 11, .turbineDrop = 600, .large = false};
  s.inletHissDb = 100;
  s.shaftPower = hp(1200), s.shaftRpm = 1700;
  s.propeller = PropellerSpec{.blades = 4, .diameter = 2.67, .chord = 0.24, .thickness = 0.07, .mismatch = 0.008, .inflowDistortion = 0.12};
  s.start = {.fuelOn = 0.13, .motoring = 0.18, .fuelOnSeconds = 6, .lightSeconds = 1.5, .idleSeconds = 22, .cutout = 0.50, .gauge = "ITT", .limit = 1000, .peak = 700, .idle = 600, .full = 760};
  s.starterOrders = {7.2, 17.5}, s.starterToneDb = 87;  // measured on a JetRanger
  s.tailpipe = 0.6;
  s.rundownSeconds = 8;
  return s;
}

TurbineSpec t56() {
  TurbineSpec s;
  s.lowRpm = 13820, s.highRpm = 13820;
  // Constant speed above low-speed ground idle: the lever moves the blades, not the note.
  s.line = {{0.0, 0.72, 0.72, 0.06, 0.72}, {0.12, 1.0, 1.0, 0.10, 1.0}, {0.60, 1.0, 1.0, 0.55, 1.0}, {1.0, 1.0, 1.0, 1.0, 1.0}};
  s.spoolSeconds = 5.0;
  s.fixedShaft = true;
  // 7 dB less than a bare compressor: the intake curves round the gearbox.
  s.tones = {{High, 37, 109}, {High, 60, 106, Rearward, 0.006}};
  s.jets = {{0.45, 280, 800}};
  s.core = {.airflow = 14.7, .inletTemperature = 610, .exitTemperature = 1350, .pressureRatio = 9.5, .turbineDrop = 560, .large = false};
  s.inletHissDb = 107;
  s.shaftPower = hp(4300), s.shaftRpm = 1020;  // what the aircraft allows; the engine is rated at 4591
  s.propeller = PropellerSpec{.blades = 4, .diameter = 4.115, .chord = 0.45, .thickness = 0.06, .mismatch = 0.010};
  s.start = {.fuelOn = 0.16, .motoring = 0.24, .fuelOnSeconds = 7, .lightSeconds = 2, .idleSeconds = 36, .cutout = 0.60, .gauge = "TIT", .limit = 850, .peak = 790, .idle = 580, .full = 1050};
  s.starterAirDb = 100;
  s.tailpipe = 2.3;
  s.rundownSeconds = 11;
  return s;
}

TurbineSpec nk12() {
  TurbineSpec s;
  s.lowRpm = 8300, s.highRpm = 8300;
  s.line = {{0.0, 0.80, 0.80, 0.08, 0.80}, {0.15, 1.0, 1.0, 0.14, 1.0}, {0.60, 1.0, 1.0, 0.55, 1.0}, {1.0, 1.0, 1.0, 1.0, 1.0}};
  s.spoolSeconds = 6.0;
  s.fixedShaft = true;
  s.tones = {{High, 30, 120}, {High, 62, 110, Rearward, 0.006}, {Shaft, 96, 100, AllRound, 0.001}};
  s.jets = {{0.80, 280, 800}};
  s.core = {.airflow = 62, .inletTemperature = 610, .exitTemperature = 1250, .pressureRatio = 9.5, .turbineDrop = 520, .large = false};
  s.inletHissDb = 118;
  s.shaftPower = hp(14795), s.shaftRpm = 734;
  s.propeller = PropellerSpec{.blades = 4, .diameter = 5.6, .chord = 0.55, .thickness = 0.07, .mismatch = 0.010, .contraRotating = true};
  s.start = {.fuelOn = 0.18, .motoring = 0.25, .fuelOnSeconds = 20, .idleSeconds = 42, .cutout = 0.56, .limit = 600, .peak = 480, .idle = 330, .full = 515};
  s.auxiliaryDb = 108;  // a small gas turbine of its own
  s.tailpipe = 4.0;
  s.rundownSeconds = 14;
  return s;
}

HelicopterSpec huey() {
  HelicopterSpec h;
  TurbineSpec& s = h.turbine;
  s.lowRpm = 25150, s.highRpm = 25150;
  s.line = {{0.0, 0.70, 0.70, 0.08, 0.90}, {0.25, 0.84, 0.84, 0.25, 1.0}, {1.0, 1.0, 1.0, 1.0, 1.0}};
  s.spoolSeconds = 3.5;
  s.tones = {{High, 28, 110}, {High, 1, 92, AllRound}, {Shaft, 20.37, 90, AllRound}};
  s.jets = {{0.40, 190, 850}};
  s.core = {.airflow = 5.0, .inletTemperature = 570, .exitTemperature = 1200, .pressureRatio = 7, .turbineDrop = 500, .large = false};
  s.inletHissDb = 112;
  s.shaftRpm = 324;
  s.start = {.fuelOn = 0.10, .motoring = 0.16, .fuelOnSeconds = 4, .lightSeconds = 2, .idleSeconds = 28, .cutout = 0.40, .limit = 760, .peak = 580, .idle = 420, .full = 610};
  s.starterOrders = {7.2, 17.5}, s.starterToneDb = 87;
  s.tailpipe = 0.8;
  s.rundownSeconds = 10;
  h.mainRotor = {.blades = 2, .diameter = 14.63, .chord = 0.533, .thickness = 0.12, .mismatch = 0.03, .inflowDistortion = 0.45, .broadband = 1.0, .whack = 0.7};
  h.tailRotor = {.blades = 2, .diameter = 2.59, .chord = 0.213, .thickness = 0.15, .mismatch = 0.02, .inflowDistortion = 0.5, .whack = 0.4};
  h.liftNewtons = 40e3, h.rotorPower = hp(1100);
  h.tailGearRatio = 5.105;
  return h;
}

template <class Make>
auto piston(Make make) {
  return [make](std::uint64_t seed) -> std::unique_ptr<Engine> { return makePistonEngine(make(), seed); };
}
template <class Make>
auto turbine(Make make) {
  return [make](std::uint64_t seed) -> std::unique_ptr<Engine> { return makeTurbineEngine(make(), seed); };
}

// Where the engine has to fire first, the moment lasts a second or two. A rotary has no
// throttle to open wide when it is flooded.
StartGuide pistonGuide(const char* starter, const char* fuel, const char* waitFor, const char* note, bool fuelFirst = false, const char* lamp = "fuel", bool wideOpen = true) { return {starter, fuel, waitFor, note, {}, fuelFirst, fuelFirst ? "" : ", a finger on f", lamp, true, wideOpen}; }

// The figures in the note are the ones the engine runs on.
StartGuide turbineGuide(const TurbineSpec& s, const char* starter, const char* fuel, const char* inReality, bool earlyHurts = true) {
  const StartSpec& start = s.start;
  const std::string dial = coreDial(s);
  char note[320];
  std::snprintf(note, sizeof note, "When %s%s reaches %.0f %%, move %s. %s (gas temperature) should rise within seconds and stay below %.0f C, the start limit. The starter cuts out at %.0f %%.",
                dial.c_str(), dial == "RPM" ? "" : " (core speed)", 100.0 * start.fuelOn, fuel, start.gauge, start.limit, 100.0 * start.cutout);
  char waitFor[32];
  std::snprintf(waitFor, sizeof waitFor, "%.0f %% %s", 100.0 * start.fuelOn, coreDial(s));
  return {starter, fuel, waitFor, note, inReality, false, earlyHurts ? ", the yellow line: below it, too little air for the fuel" : ", the yellow line"};
}

std::vector<Aircraft> buildCatalog() {
  std::vector<Aircraft> list;

  list.push_back({.id = "cessna172", .name = "Cessna 172S Skyhawk", .engine = "Lycoming IO-360-L2A, flat-four, 180 hp",
                  .family = "Light piston",
                  .description = "Propeller and exhaust share one harmonic series, so nothing beats: a hard-edged, single-minded blare.",
                  .mounts = {{0, 0, 1.2}},
                  .flybySpeed = 60, .flybyHeight = 60, .flybyOffset = 20, .flybyThrottle = 0.9, .rampDistance = 8, .rampBearing = 60,
                  .sourceSize = 1.9, .cockpit = {-1.8, 0.3, 1.7}, .cockpitIsolationDb = 16, .startSeconds = 5,
                  .facts = {{"Firing order", "1-3-2-4"}, {"Propeller", "2 blades, 1.93 m, direct drive"}, {"Maximum", "2700 rpm (2300 to 2400 standing still)"}},
                  .start = pistonGuide("ignition key to START", "the red MIXTURE knob to RICH", "the first cylinders to fire",
                                       "It is primed already. Crank with the mixture at cut-off; the moment it fires, push the knob to RICH. Sooner floods it, later starves it."),
                  .makeEngine = piston(lycomingIO360)});

  list.push_back({.id = "rotax912", .name = "Tecnam P92 (ultralight)", .engine = "Rotax 912 ULS, geared flat-four, 100 hp",
                  .family = "Light piston",
                  .description = "Thin and busy. The 2.43:1 gearbox puts propeller and engine on two unrelated notes.",
                  .mounts = {{0, 0, 1.2}},
                  .flybySpeed = 50, .flybyHeight = 50, .flybyOffset = 20, .flybyThrottle = 0.85, .rampDistance = 8, .rampBearing = 60,
                  .sourceSize = 1.7, .cockpit = {-1.5, 0.3, 1.6}, .cockpitIsolationDb = 15, .startSeconds = 4,
                  .facts = {{"Firing order", "1-4-2-3"}, {"Propeller", "3 blades, 1.70 m, geared 2.43:1"}, {"Take-off", "5800 rpm"}},
                  .start = pistonGuide("the key to START", "both IGNITION switches", "",
                                       "No mixture lever here, and no primer: choke and carburettors see to the fuel. Ignition on, then crank. Below 220 rpm there is no spark.", true, "ignition"),
                  .makeEngine = piston(rotax912)});

  list.push_back({.id = "sr22", .name = "Cirrus SR22", .engine = "Continental IO-550-N, flat-six, 310 hp",
                  .family = "Light piston",
                  .description = "Three blades, six cylinders: propeller and engine meet on the same note, an octave above each bank.",
                  .mounts = {{0, 0, 1.3}},
                  .flybySpeed = 85, .flybyHeight = 70, .flybyOffset = 25, .flybyThrottle = 0.9, .rampDistance = 9, .rampBearing = 60,
                  .sourceSize = 2, .cockpit = {-2.0, 0.3, 1.7}, .cockpitIsolationDb = 18, .startSeconds = 5,
                  .facts = {{"Firing order", "1-6-3-2-5-4"}, {"Propeller", "3 blades, 1.98 m, direct drive"}, {"Take-off", "2700 rpm"}},
                  .start = pistonGuide("ignition key to START", "FUEL PUMP to PRIME", "two seconds of priming",
                                       "The mixture is rich from the start. Prime for about two seconds, then crank. Much longer floods it. On the real one the pump goes to BOOST before the start.", true),
                  .makeEngine = piston(continentalIO550)});

  list.push_back({.id = "beaver", .name = "de Havilland Canada DHC-2 Beaver", .engine = "Pratt & Whitney R-985 Wasp Junior, 9-cylinder radial, 450 hp",
                  .family = "Radial",
                  .description = "Loose, galloping idle. At full power the blade tips reach Mach 0.92 and tear the air.",
                  .mounts = {{0, 0, 2.0}},
                  .flybySpeed = 58, .flybyHeight = 60, .flybyOffset = 25, .flybyThrottle = 0.85, .rampDistance = 10, .rampBearing = 55,
                  .sourceSize = 2.6, .cockpit = {-2.2, 0.4, 2.4}, .cockpitIsolationDb = 15, .startSeconds = 7,
                  .facts = {{"Firing order", "1-3-5-7-9-2-4-6-8"}, {"Propeller", "2 blades, 2.59 m, direct drive"}, {"Take-off", "2300 rpm"}},
                  .start = pistonGuide("STARTER switch", "the MAGNETO switch to BOTH", "four blades to pass",
                                       "Fuel goes in with the hand primer first. Crank four blades to see that no oil locks a lower cylinder, then the magnetos. Sooner and it can kick back.", false, "magnetos"),
                  .makeEngine = piston(waspJunior)});

  list.push_back({.id = "corsair", .name = "Vought F4U-1 Corsair", .engine = "Pratt & Whitney R-2800 Double Wasp, 18-cylinder radial, 2000 hp",
                  .family = "Radial",
                  .description = "A big slow propeller locked to the crank makes one enormous low note, with six unevenly firing stacks growling on top.",
                  .mounts = {{0, 0, 2.3}},
                  .flybySpeed = 140, .flybyHeight = 40, .flybyOffset = 30, .flybyThrottle = 0.9, .rampDistance = 12, .rampBearing = 55,
                  .sourceSize = 4, .cockpit = {-3.8, 0, 3.0}, .cockpitIsolationDb = 16, .startSeconds = 4,
                  .facts = {{"Firing order", "1-12-5-16-9-2-13-6-17-10-3-14-7-18-11-4-15-8"}, {"Propeller", "3 blades, 4.06 m, geared 2:1"}, {"Take-off", "2700 rpm"}},
                  .start = pistonGuide("STARTER switch: fires a cartridge", "the MIXTURE lever to AUTO RICH", "it to fire on the prime",
                                       "One cartridge gives one short kick. It fires on the prime: mixture to AUTO RICH that instant, or it dies again."),
                  .makeEngine = piston(doubleWasp)});

  list.push_back({.id = "spitfire", .name = "Supermarine Spitfire Mk IX", .engine = "Rolls-Royce Merlin 66, V-12, 1580 hp",
                  .family = "V-12",
                  .description = "Twelve open stubs crackling over a propeller geared just off order two. At part power its third harmonic grinds against the exhaust about ten times a second.",
                  .mounts = {{0, 0, 1.9}},
                  .flybySpeed = 135, .flybyHeight = 35, .flybyOffset = 30, .flybyThrottle = 0.85, .rampDistance = 10, .rampBearing = 70,
                  .sourceSize = 3.3, .cockpit = {-3.0, 0, 2.3}, .cockpitIsolationDb = 15, .startSeconds = 6,
                  .facts = {{"Firing order", "1A-6B-4A-3B-2A-5B-6A-1B-3A-4B-5A-2B"}, {"Propeller", "4 blades, 3.28 m, geared 44:21"}, {"Combat power", "3000 rpm, +18 lb boost, 1580 hp at 16 000 ft"}},
                  .start = pistonGuide("STARTER and BOOSTER COIL buttons", "the fuel CUT-OFF lever forward", "it to fire on the prime",
                                       "Six strokes of the primer are in. Keep the starter in; when it fires, open the cut-off. Open it early and the supercharger floods."),
                  .makeEngine = piston([] { return merlin(3.277, 21.0 / 44.0, 7.06, 1580, 2.25); })});

  list.push_back({.id = "mustang", .name = "North American P-51D Mustang", .engine = "Packard V-1650-7 Merlin, V-12, 1490 hp",
                  .family = "V-12",
                  .description = "The same heart in a slipperier airframe, with a bigger propeller. Listen to it arrive.",
                  .mounts = {{0, 0, 2.0}},
                  .flybySpeed = 165, .flybyHeight = 30, .flybyOffset = 40, .flybyThrottle = 0.9, .rampDistance = 10, .rampBearing = 75,
                  .sourceSize = 3.4, .cockpit = {-3.4, 0, 2.5}, .cockpitIsolationDb = 17, .startSeconds = 6,
                  .facts = {{"Firing order", "1A-6B-4A-3B-2A-5B-6A-1B-3A-4B-5A-2B"}, {"Propeller", "4 blades, 3.40 m, geared 48:23"}, {"Take-off", "3000 rpm, 61 inHg"}},
                  .start = pistonGuide("STARTER switch", "the MIXTURE lever to RUN", "it to fire on the prime",
                                       "Primed for three seconds. Crank with the mixture at idle cut-off, and move it to RUN as it fires. If it dies, straight back to cut-off."),
                  .makeEngine = piston([] { return merlin(3.404, 23.0 / 48.0, 5.80, 1490, 2.07); })});

  list.push_back({.id = "nieuport28", .name = "Nieuport 28", .engine = "Gnome Monosoupape 9N, rotary, 160 hp",
                  .family = "Rotary",
                  .description = "The whole engine spins. There is no throttle worth the name: pilots blip the ignition instead. So can you.",
                  .special = "blip switch",
                  .mounts = {{0, 0, 1.6}},
                  .flybySpeed = 50, .flybyHeight = 40, .flybyOffset = 20, .flybyThrottle = 0.95, .rampDistance = 8, .rampBearing = 60,
                  .sourceSize = 2.5, .cockpit = {-1.8, 0, 2.0}, .cockpitIsolationDb = 8, .startSeconds = 5,
                  .facts = {{"Firing order", "1-3-5-7-9-2-4-6-8"}, {"Propeller", "2 blades, 2.50 m, bolted to the engine"}, {"Maximum", "1350 rpm"}},
                  .start = pistonGuide("contact! A mechanic swings the propeller", "the FUEL lever", "it to fire on the prime",
                                       "The mechanic has primed the cylinders. It fires on that alone: open the fuel a second or two later. Too early floods it; the real one could catch fire.", false, "fuel", false),
                  .makeEngine = piston(gnome)});

  list.push_back({.id = "b737", .name = "Boeing 737-800", .engine = "CFM56-7B, high-bypass turbofan, 117 kN", .family = "Airliner",
                  .description = "Clean 24-blade whine at idle that shatters into buzz-saw past about 85 % N1.",
                  .mounts = {{0, 4.8, 1.4}, {0, -4.8, 1.4}},
                  .flybySpeed = 80, .flybyHeight = 150, .flybyOffset = 60, .flybyThrottle = 0.9, .rampDistance = 35, .rampBearing = 45,
                  .sourceSize = 1.55, .cockpit = {13.0, 0.5, 3.5}, .cockpitIsolationDb = 34, .startSeconds = 52, .spoolSeconds = 6,
                  .facts = {{"Fan", "24 blades, 1.55 m"}, {"N1 100 %", "5175 rpm"}, {"N2 100 %", "14 460 rpm"}, {"Bypass ratio", "5.1"}},
                  .start = turbineGuide(cfm56(), "ENGINE START switch to GRD", "the START LEVER to IDLE", "The crew really does this by hand on every start."),
                  .makeEngine = turbine(cfm56)});

  list.push_back({.id = "b757", .name = "Boeing 757-200", .engine = "Rolls-Royce RB211-535E4, three-spool turbofan, 178 kN", .family = "Airliner",
                  .description = "The famous buzz. At take-off the tips of 22 wide blades outrun sound and the whine turns into a 71 Hz rasp. Loudest about 60 degrees off the nose.",
                  .mounts = {{0, 6.5, 2.0}, {0, -6.5, 2.0}}, .leftRight = true,
                  .flybySpeed = 82, .flybyHeight = 150, .flybyOffset = 60, .flybyThrottle = 0.95, .rampDistance = 40, .rampBearing = 50,
                  .sourceSize = 1.88, .cockpit = {17.0, 0.5, 4.5}, .cockpitIsolationDb = 34, .startSeconds = 55, .spoolSeconds = 6.5,
                  .facts = {{"Fan", "22 wide-chord blades, 1.88 m"}, {"N1 100 %", "4500 rpm; 75 Hz"}, {"N2 100 %", "7000 rpm"}, {"N3 100 %", "10 611 rpm"}, {"Bypass ratio", "4.3, one mixed nozzle"}},
                  .start = turbineGuide(rb211(), "ENG START selector to GND", "the FUEL CONTROL switch to RUN", "By hand on every start: this one has no computer to time it."),
                  .makeEngine = turbine(rb211)});

  list.push_back({.id = "b777", .name = "Boeing 777-300ER", .engine = "GE90-115B, high-bypass turbofan, 514 kN", .family = "Large turbofan",
                  .description = "A fan 3.25 m across, nearly the width of a 737 cabin. Idle hums at 181 Hz; take-off saws away in steps of 39 Hz.",
                  .mounts = {{0, 9.6, 2.6}, {0, -9.6, 2.6}}, .leftRight = true,
                  .flybySpeed = 85, .flybyHeight = 200, .flybyOffset = 80, .flybyThrottle = 0.95, .rampDistance = 55, .rampBearing = 45,
                  .sourceSize = 3.25, .cockpit = {28.0, 0.5, 6.0}, .cockpitIsolationDb = 34, .startSeconds = 90, .spoolSeconds = 8.5,
                  .facts = {{"Fan", "22 blades, 3.25 m"}, {"N1 100 %", "2355 rpm"}, {"N2 100 %", "9332 rpm"}, {"Bypass ratio", "about 7.2"}},
                  .start = turbineGuide(ge90(), "START selector to START", "the FUEL CONTROL switch to RUN", "Normally the engine computer times the fuel, after 18 s of extra motoring. This is the manual start."),
                  .makeEngine = turbine(ge90)});

  list.push_back({.id = "b777x", .name = "Boeing 777-9", .engine = "GE9X-105B1A, high-bypass turbofan, 489 kN", .family = "Large turbofan",
                  .description = "The largest fan ever hung on a wing, and only sixteen blades to fill it. The lowest whine of the lot.",
                  .mounts = {{0, 9.9, 2.7}, {0, -9.9, 2.7}}, .leftRight = true,
                  .flybySpeed = 85, .flybyHeight = 200, .flybyOffset = 80, .flybyThrottle = 0.95, .rampDistance = 55, .rampBearing = 45,
                  .sourceSize = 3.4, .cockpit = {29.0, 0.5, 6.0}, .cockpitIsolationDb = 34, .startSeconds = 98, .spoolSeconds = 8.5,
                  .facts = {{"Fan", "16 blades, 3.40 m"}, {"N1 100 %", "2355 rpm"}, {"N2 100 %", "9561 rpm"}, {"Bypass ratio", "9.9"}},
                  .start = turbineGuide(ge9x(), "START selector to START", "the FUEL CONTROL switch to RUN", "The real one times its own fuel. I found no figures for it, so these lean on the GE90."),
                  .makeEngine = turbine(ge9x)});

  list.push_back({.id = "a380", .name = "Airbus A380-800", .engine = "Rolls-Royce Trent 972, three-spool turbofan, 341 kN", .family = "Large turbofan",
                  .description = "Four engines, three shafts in each, none of them in tune: a slow-moving chord over a smooth, wide roar.",
                  .mounts = {{5, 14.9, 2.9}, {5, -14.9, 2.9}, {-6, 25.7, 3.6}, {-6, -25.7, 3.6}},
                  .flybySpeed = 82, .flybyHeight = 200, .flybyOffset = 80, .flybyThrottle = 0.95, .rampDistance = 70, .rampBearing = 45,
                  .sourceSize = 2.95, .cockpit = {30.0, 0.5, 7.0}, .cockpitIsolationDb = 36, .startSeconds = 56, .spoolSeconds = 7.5,
                  .facts = {{"Fan", "24 blades, 2.95 m"}, {"N1 100 %", "2900 rpm"}, {"N2 100 %", "8300 rpm"}, {"N3 100 %", "12 200 rpm"}},
                  .start = turbineGuide(trent900(), "MAN START button", "the ENG MASTER lever to ON", "Normally the engine computer does all of it. This is the manual start, with figures from its sister engines."),
                  .makeEngine = turbine(trent900)});

  list.push_back({.id = "a350", .name = "Airbus A350-900", .engine = "Rolls-Royce Trent XWB-84, three-spool turbofan, 375 kN", .family = "Large turbofan",
                  .description = "Vane count chosen to hold back the blade tone, so with the lever at 60 % its octave sings louder. On the ground it refuses to dwell at 67-80 % N1.",
                  .mounts = {{0, 10.5, 2.7}, {0, -10.5, 2.7}},
                  .flybySpeed = 82, .flybyHeight = 180, .flybyOffset = 70, .flybyThrottle = 0.95, .rampDistance = 50, .rampBearing = 45,
                  .sourceSize = 3, .cockpit = {26.0, 0.5, 5.5}, .cockpitIsolationDb = 36, .startSeconds = 59, .spoolSeconds = 7.5,
                  .facts = {{"Fan", "22 blades, 3.00 m, 48 stator vanes"}, {"N1 100 %", "2700 rpm"}, {"N2 100 %", "8200 rpm"}, {"N3 100 %", "12 600 rpm"}},
                  .start = turbineGuide(trentXwb(), "MAN START button", "the ENG MASTER lever to ON", "Normally the engine computer does all of it. This is the manual start."),
                  .makeEngine = turbine(trentXwb)});

  list.push_back({.id = "b747", .name = "Boeing 747-400", .engine = "General Electric CF6-80C2B1F, high-bypass turbofan, 258 kN", .family = "Large turbofan",
                  .description = "The big-fan whine of the 1980s: 38 narrow blades put it an octave or more above the newer wide-bodies, times four.",
                  .mounts = {{4, 11.7, 2.4}, {4, -11.7, 2.4}, {-8, 20.8, 3.1}, {-8, -20.8, 3.1}},
                  .flybySpeed = 88, .flybyHeight = 180, .flybyOffset = 70, .flybyThrottle = 0.95, .rampDistance = 60, .rampBearing = 45,
                  .sourceSize = 2.36, .cockpit = {27.0, 0.5, 8.5}, .cockpitIsolationDb = 34, .startSeconds = 55, .spoolSeconds = 6.5,
                  .facts = {{"Fan", "38 blades, 2.36 m, 80 stator vanes"}, {"N1 100 %", "3280 rpm"}, {"N2 100 %", "9827 rpm"}, {"Bypass ratio", "5.15"}},
                  .start = turbineGuide(cf6(), "pull the START switch", "the FUEL CONTROL switch to RUN", "With AUTOSTART on, the computer times the fuel. This is the manual start."),
                  .makeEngine = turbine(cf6)});

  list.push_back({.id = "b787", .name = "Boeing 787-8", .engine = "General Electric GEnx-1B70, high-bypass turbofan, 322 kN", .family = "Large turbofan",
                  .description = "Slow tips and a well-lined intake keep the buzz-saw down even at take-off: a soft hum and rushing air. Electric motors start it, with a long, patient whine.",
                  .mounts = {{0, 9.7, 2.4}, {0, -9.7, 2.4}}, .leftRight = true,
                  .flybySpeed = 82, .flybyHeight = 180, .flybyOffset = 70, .flybyThrottle = 0.95, .rampDistance = 50, .rampBearing = 45,
                  .sourceSize = 2.82, .cockpit = {22.0, 0.5, 5.0}, .cockpitIsolationDb = 36, .startSeconds = 96, .spoolSeconds = 7.5,
                  .facts = {{"Fan", "18 blades, 2.82 m"}, {"N1 100 %", "2560 rpm"}, {"N2 100 %", "11 377 rpm"}, {"Bypass ratio", "about 9"}},
                  .start = turbineGuide(genx(), "START selector to START", "the FUEL CONTROL switch to RUN", "The real 787 has no manual start: its computer times the fuel. Here you are the computer, and the 20 % is an estimate."),
                  .makeEngine = turbine(genx)});

  list.push_back({.id = "b727", .name = "Boeing 727-200", .engine = "Pratt & Whitney JT8D, low-bypass turbofan, 64 kN", .family = "Airliner",
                  .description = "Inlet guide vanes make a siren of the fan; the unmuffled 450 m/s jet tears calico behind it.",
                  .mounts = {{-10, 2.9, 3.6}, {-12, 0, 4.2}, {-10, -2.9, 3.6}},
                  .flybySpeed = 82, .flybyHeight = 180, .flybyOffset = 60, .flybyThrottle = 0.95, .rampDistance = 45, .rampBearing = 60,
                  .sourceSize = 2.5, .cockpit = {16.0, 0.5, 4.0}, .cockpitIsolationDb = 32, .startSeconds = 39, .spoolSeconds = 6.5,
                  .facts = {{"Fan", "27 first-stage blades behind 19 guide vanes"}, {"N1 100 %", "8590 rpm"}, {"N2 100 %", "12 250 rpm"}, {"Jet", "448 m/s, mixed"}},
                  .start = turbineGuide(jt8d(), "START switch to GROUND", "the START LEVER to IDLE", "All by hand: the crew lets the switch go too, and no computer saves the engine."),
                  .makeEngine = turbine(jt8d)});

  list.push_back({.id = "concorde", .name = "Aérospatiale/BAC Concorde", .engine = "Rolls-Royce/SNECMA Olympus 593, turbojet, 169 kN with reheat", .family = "Airliner",
                  .description = "Four jets, 884 m/s with reheat. Little but shear-layer violence and crackle.",
                  .special = "reheat",
                  .mounts = {{-12, 6.4, 3.4}, {-12, 4.6, 3.4}, {-12, -4.6, 3.4}, {-12, -6.4, 3.4}},
                  .flybySpeed = 105, .flybyHeight = 220, .flybyOffset = 100, .flybyThrottle = 1.0, .rampDistance = 70, .rampBearing = 130,
                  .sourceSize = 3, .cockpit = {20.0, 0.5, 5.0}, .cockpitIsolationDb = 32, .startSeconds = 50, .spoolSeconds = 5,
                  .facts = {{"Spools", "7 + 7 compressor stages, no bypass"}, {"N1 100 %", "6500 rpm"}, {"N2 100 %", "8530 rpm"}, {"Jet", "884 m/s with reheat"}},
                  .start = turbineGuide(olympus(), "START/RELIGHT selector to START", "the HP VALVE switch to OPEN", "The flight engineer's job, by hand."),
                  .makeEngine = turbine(olympus)});

  list.push_back({.id = "f104", .name = "Lockheed F-104G Starfighter", .engine = "General Electric J79-GE-11A, turbojet with afterburner", .family = "Fast jet",
                  .description = "Put the lever near 45 % and hold it at 82-83 % rpm: the famous howl.",
                  .special = "afterburner",
                  .mounts = {{0, 0, 1.8}},
                  .flybySpeed = 170, .flybyHeight = 100, .flybyOffset = 80, .flybyThrottle = 1.0, .rampDistance = 40, .rampBearing = 130,
                  .sourceSize = 2, .cockpit = {5.0, 0, 2.2}, .cockpitIsolationDb = 30, .startSeconds = 47, .spoolSeconds = 3.5,
                  .facts = {{"Compressor", "17 stages on one spool"}, {"100 %", "7460 rpm"}, {"Jet", "about 685 m/s dry, 975 m/s in afterburner (est.)"}},
                  .start = turbineGuide(j79(), "START switch, and ground air", "the THROTTLE from OFF to IDLE", "Every start is by hand. Ground crew shut the air off on the pilot's signal."),
                  .makeEngine = turbine(j79)});

  list.push_back({.id = "f16", .name = "General Dynamics F-16C", .engine = "General Electric F110-GE-129, afterburning turbofan, 129 kN", .family = "Fast jet",
                  .description = "Jet-fuel starter, thin fan whine, then the burner: supersonic jet noise with genuine crackle.",
                  .special = "afterburner",
                  .mounts = {{0, 0, 1.6}},
                  .flybySpeed = 180, .flybyHeight = 100, .flybyOffset = 80, .flybyThrottle = 1.0, .rampDistance = 40, .rampBearing = 130,
                  .sourceSize = 2.2, .cockpit = {5.0, 0, 2.4}, .cockpitIsolationDb = 30, .startSeconds = 56, .spoolSeconds = 3.2,
                  .facts = {{"Bypass ratio", "0.76"}, {"N1 100 %", "8700 rpm (est.)"}, {"N2 100 %", "14 460 rpm (est.)"}, {"Jet", "about 630 m/s dry, 990 m/s in afterburner (est.)"}},
                  .start = turbineGuide(f110(), "JFS switch to START 2", "the THROTTLE from OFF to IDLE", "The pilot picks the moment: N2 is the gauge marked RPM. If FTIT races past 750 C, expect a hot start."),
                  .makeEngine = turbine(f110)});

  list.push_back({.id = "pc12", .name = "Pilatus PC-12 NG", .engine = "Pratt & Whitney Canada PT6A-67P, turboprop, 1200 shp", .family = "Turboprop",
                  .description = "Two sounds that ignore each other: a 37 500 rpm gas generator and a propeller governed to 1700.",
                  .mounts = {{0, 0, 1.9}},
                  .flybySpeed = 95, .flybyHeight = 80, .flybyOffset = 30, .flybyThrottle = 0.9, .rampDistance = 12, .rampBearing = 60,
                  .sourceSize = 2.67, .cockpit = {-3.0, 0.4, 2.3}, .cockpitIsolationDb = 20, .startSeconds = 28, .spoolSeconds = 3.5,
                  .facts = {{"Gas generator", "37 500 rpm"}, {"Propeller", "4 blades, 2.67 m, 1700 rpm"}, {"Blade rate", "113 Hz"}},
                  .start = turbineGuide(pt6(), "STARTER switch", "the CONDITION LEVER to GROUND IDLE", "By hand. On the real one, a few per cent more gives a cooler start."),
                  .makeEngine = turbine(pt6)});

  list.push_back({.id = "c130", .name = "Lockheed C-130H Hercules", .engine = "Allison T56-A-15, turboprop, 4591 shp, limited to 4300", .family = "Turboprop",
                  .description = "Above low-speed ground idle the rpm holds: more power is a bigger bite, not a higher note. Unsynchronised, four 68 Hz notes throb slowly.",
                  .mounts = {{0, 10.2, 3.8}, {0, 5.0, 3.8}, {0, -5.0, 3.8}, {0, -10.2, 3.8}},
                  .flybySpeed = 95, .flybyHeight = 100, .flybyOffset = 50, .flybyThrottle = 0.9, .rampDistance = 35, .rampBearing = 55,
                  .sourceSize = 4.1, .cockpit = {7.0, 0.5, 4.5}, .cockpitIsolationDb = 24, .startSeconds = 43, .spoolSeconds = 5,
                  .facts = {{"Turbine", "13 820 rpm on a single shaft"}, {"Propeller", "4 blades, 4.11 m, 1020 rpm"}, {"Blade rate", "68 Hz; 49 Hz at low-speed ground idle"}},
                  .start = turbineGuide(t56(), "ENGINE GROUND START button", "the FUEL VALVE to OPEN", "On the real one the condition lever is at RUN and a speed switch opens the valve. Here you are the switch."),
                  .makeEngine = turbine(t56)});

  list.push_back({.id = "tu95", .name = "Tupolev Tu-95 Bear", .engine = "Kuznetsov NK-12MV, turboprop, 14 795 ehp", .family = "Turboprop",
                  .description = "Each rear propeller chops the wake of the front one, throwing a saw-toothed roar straight ahead, where other propellers are quiet.",
                  .mounts = {{0, 13.0, 4.5}, {0, 6.5, 4.5}, {0, -6.5, 4.5}, {0, -13.0, 4.5}},
                  .flybySpeed = 130, .flybyHeight = 200, .flybyOffset = 80, .flybyThrottle = 0.95, .rampDistance = 55, .rampBearing = 50,
                  .sourceSize = 5.6, .cockpit = {15.0, 0.5, 5.0}, .cockpitIsolationDb = 24, .startSeconds = 62, .spoolSeconds = 6,
                  .facts = {{"Turbine", "8300 rpm on a single shaft"}, {"Propellers", "4 + 4 contra-rotating blades, 5.6 m, 734 rpm"}, {"Blade rate", "49 Hz per rotor"}},
                  .start = turbineGuide(nk12(), "turbostarter", "the STOP-COCK to OPEN", "A small gas turbine turns the big one. All figures here are estimates."),
                  .makeEngine = turbine(nk12)});

  list.push_back({.id = "huey", .name = "Bell UH-1H Iroquois (Huey)", .engine = "Lycoming T53-L-13B, turboshaft, 1400 shp", .family = "Helicopter",
                  .description = "Two long blades slapping their own wake 10.8 times a second, with a tail rotor buzzing at 55 Hz that never lines up.",
                  .mounts = {{0, 0, 3.5}},
                  .flybySpeed = 50, .flybyHeight = 60, .flybyOffset = 40, .flybyThrottle = 0.85, .rampDistance = 20, .rampBearing = 50,
                  .sourceSize = 2, .cockpit = {2.0, 0.6, 1.8}, .cockpitIsolationDb = 20, .startSeconds = 32, .spoolSeconds = 3.5,
                  .facts = {{"Main rotor", "2 blades, 14.63 m, 324 rpm"}, {"Tail rotor", "2 blades, 2.59 m, 1654 rpm"}, {"Gas producer", "25 150 rpm"}},
                  .start = turbineGuide(huey().turbine, "START trigger on the collective", "the twist-grip THROTTLE to START", "On the real one the grip is set first and fuel flows from 8-13 %, so early does no harm. The pilot lets go of the trigger; here it lets go by itself.", false),
                  .makeEngine = [](std::uint64_t seed) { return makeHelicopter(huey(), seed); }});

  list.push_back({.id = "v1", .name = "Fieseler Fi 103 (V-1)", .engine = "Argus As 014, pulsejet, about 3 kN", .family = "Pulsejet",
                  .description = "No rotating parts. A chamber, a grid of flaps and a pipe that finds its own 45 Hz. When the noise stopped, people below took cover.",
                  .mounts = {{0, 0, 1.8}},
                  .flybySpeed = 160, .flybyHeight = 150, .flybyOffset = 60, .flybyThrottle = 1.0, .rampDistance = 25, .rampBearing = 100,
                  .sourceSize = 0.4, .cockpit = {3.0, 0, 1.0}, .cockpitIsolationDb = 14, .startSeconds = 5,
                  .facts = {{"Tail pipe", "0.384 m bore, engine 3.66 m overall"}, {"Pulse rate", "about 45 Hz, emergent"}},
                  .start = StartGuide{"compressed air and spark plug", "the FUEL VALVE to OPEN", "a second of air and sparks", "There is nothing to spin up. Air and spark first, then fuel: it bangs, and finds its own rhythm.", "A ground crew did this from a trolley beside the ramp."},
                  .makeEngine = [](std::uint64_t seed) { return makePulsejet({}, seed); }});
  return list;
}

}  // namespace

const std::vector<Aircraft>& catalog() {
  static const std::vector<Aircraft> list = buildCatalog();
  return list;
}

const Aircraft* findAircraft(const std::string& id) {
  const Aircraft* match = nullptr;
  for (const Aircraft& a : catalog()) {
    if (a.id == id) return &a;
    if (!id.empty() && a.id.rfind(id, 0) == 0) {
      if (match) return nullptr;  // ambiguous
      match = &a;
    }
  }
  return match;
}

}  // namespace aero
