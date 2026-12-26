// Gas turbines: turbojets, turbofans (two and three spools), turboprops and
// turboshafts.
//
// Each audible part has its own generator with its own beam pattern: fan
// (fan_noise.hpp), jets (jet_noise.hpp), combustor, compressor and turbine
// blade lines, and a propeller where there is one. Every tone is tied to the
// real spool speed and blade count, so pitch relations are right at any power.
#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "core_start.hpp"
#include "engine.hpp"
#include "fan_noise.hpp"
#include "jet_noise.hpp"
#include "propeller.hpp"

namespace aero {

// Steady operating line. Speeds are fractions of the 100 % ratings, power is
// the fraction of maximum jet thrust or shaft power.
struct OperatingPoint {
  double lever = 0.0;
  double low = 0.2;    // fan / low-pressure spool, "N1"
  double high = 0.6;   // the spool the starter turns: "N2", or "N3" on a Trent
  double power = 0.05;
  double shaft = 0.0;  // propeller or rotor speed, fraction of rated
  double mid = 0.0;    // intermediate spool of three-shaft engines
};

enum class Spool { Low, Mid, High, Shaft };
enum class Facing { Forward, Rearward, AllRound };

struct ToneSpec {
  Spool spool = Spool::High;
  double order = 38;       // cycles per revolution (usually a blade count)
  double db = 100;         // SPL at 1 m on the beam axis at full speed
  Facing facing = Facing::Forward;
  double spread = 0.0006;  // relative line width; shear layers smear aft tones
  double plusHigh = 0;     // cycles per high-spool revolution added on top: rows on two shafts interacting
};

// Combustion noise by the SAE ARP876 / GE correlation.
struct CoreCycle {
  double airflow = 50;              // kg/s through the combustor
  double inletTemperature = 800;    // K
  double exitTemperature = 1650;    // K
  double pressureRatio = 30;        // combustor pressure over ambient
  double turbineDrop = 850;         // K, total-temperature drop across the turbines
  double muffling = 0.0;            // dB, hot-stream liners and the bypass stream around the core
  bool large = true;                // separate constants for big turbofans
};
double corePowerLevelDb(const CoreCycle& cycle);  // sound power, dB re 1 pW

struct TurbineSpec {
  double lowRpm = 5000;   // the 100 % ratings
  double midRpm = 0;      // three-spool engines only
  double highRpm = 14000; // 0 if the engine has a single spool
  std::vector<OperatingPoint> line;  // idle first
  double spoolSeconds = 6.0;         // idle to full power

  std::optional<FanSpec> fan;
  std::vector<ToneSpec> tones;
  std::vector<JetStream> jets;            // hot core first, bypass second
  std::optional<JetStream> reheat;        // replaces jets[0] with the burner lit
  bool underWing = false;                 // the jet blows along close below a wing
  CoreCycle core;
  double shockNoise = 0.0;                // 0..1, under-expanded nozzles
  double howl = 0.0;                      // J79 party trick
  double inletHissDb = 0.0;               // compressor broadband at the intake

  double shaftPower = 0.0;                // W at full power
  double shaftRpm = 0.0;                  // propeller rpm at 100 %
  std::optional<PropellerSpec> propeller;
  bool fixedShaft = false;                // propeller geared to the only spool

  StartSpec start;
  double starterAirDb = 0.0;              // air blowing out of an air starter, 0 = it has none
  std::array<double, 2> starterOrders{};  // whines of an electric one, cycles per spool revolution, 0 = none
  double starterToneDb = 0.0;             // each of them, and the noise of its brushes
  double auxiliaryDb = 0.0;               // small gas turbine that does the turning, 0 = none
  double tailpipe = 0.0;                  // m from turbine to nozzle, 0 = too short to hum
  double fanLag = 2.0;                    // how late the fan follows the core in a start: idle speed times climb to this power
  double startGrowlDb = 0.0;              // big fans moan at blade rate while they spool up
  double rundownSeconds = 9;

  // Band of fan speeds the control system will not dwell in while parked.
  double keepOutFrom = 0.0, keepOutTo = 0.0;
};

// What the cockpit calls the speed that the starter drives.
const char* coreDial(const TurbineSpec& spec);

std::unique_ptr<ShaftEngine> makeTurbineEngine(const TurbineSpec& spec, std::uint64_t seed);

}  // namespace aero
