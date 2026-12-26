// How a gas turbine gets from standing still to idle, and what goes wrong.
//
// One spool, one flame, one thermometer. The starter turns the core, igniters
// light the fuel, and the turbine begins to help, but until the core sustains
// itself it cannot do without the starter. Exhaust temperature is fuel over air.
// The valve passes a minimum flow however slowly the core breathes, so fuel let
// in early burns in too little air: the start runs hot, the compressor stalls
// and the speed hangs. Fuel that waits for a flame collects, and goes up all at
// once when it finds one. None of these outcomes is scripted.
#pragma once

#include "dsp.hpp"

namespace aero {

// Speeds are fractions of the rated core speed, temperatures degrees Celsius.
struct StartSpec {
  double fuelOn = 0.22;        // where the crew opens the fuel
  double motoring = 0.25;      // the most the starter manages alone
  double fuelOnSeconds = 14;   // starter to fuelOn
  double dwellSeconds = 0;     // further dry motoring, to straighten a bowed rotor
  double lightSeconds = 3;     // fuel to flame
  double idleSeconds = 26;     // fuel to idle
  double cutout = 0.50;        // the starter lets go
  const char* gauge = "EGT";   // what this cockpit calls the exhaust temperature
  double limit = 725;          // during a start
  double peak = 560;           // of a good start
  double idle = 450;
  double full = 850;           // at take-off power
};

class CoreStart {
 public:
  CoreStart(const StartSpec& spec, double idleSpeed, double coastSeconds, double kindling = 1.0);

  void step(double dt, bool starter, bool fuel);
  void runAt(double speed, double temperature, double dt);  // above idle others decide; the metal still warms
  void settle(double speed, double temperature);

  double speed() const { return speed_; }
  double temperature() const { return probe_; }  // on the dial
  double flame() const { return flame_; }        // 0..1
  double stall() const { return stall_; }        // 0..1, compressor in trouble
  bool lit() const { return lit_; }
  bool turning() const { return engaged_; }      // the starter is doing something
  double takeBang();   // size of a light-off since the last call, 1 = a normal one

  bool hot() const { return probe_ > spec_.limit; }
  bool carriesItself() const { return speed_ > lerp(spec_.fuelOn, spec_.cutout, kSustaining); }  // while it burns, without the starter
  bool hung() const { return hangs_ > 3.0; }
  bool wet() const { return puddle_ > 0.30 * minimumFlow_; }  // unburnt fuel aboard
  double hottest() const { return hottest_; }    // since the fuel last went on
  double waiting() const { return waiting_; }    // s, fuel on and no flame
  const StartSpec& spec() const { return spec_; }

 private:
  double usualRise(double speed) const;   // K above ambient on a good start
  double usualGain(double speed) const;   // 1/s, acceleration on a good start
  double starterHelp(double speed) const;
  // Below the proper speed the turbine is of little use, however hot its gas.
  double bite(double speed) const { return std::pow(std::min(1.0, speed / spec_.fuelOn), 3.0); }

  static constexpr double kSustaining = 0.6;  // of the way from fuel-on to cut-out

  StartSpec spec_;
  double idleSpeed_, coast_, kindlingRate_;
  double cranking_ = 1.0, starterStall_ = 0.0;  // drag time constant with the starter meshed, its torque at rest
  double minimumFlow_ = 0.0, gain_ = 1.0;

  double speed_ = 0.0, probe_ = 15.0, rise_ = 0.0, metal_ = 0.0;
  double flame_ = 0.0, kindling_ = 0.0, puddle_ = 0.0, stall_ = 0.0, bang_ = 0.0;
  double hangs_ = 0.0, hottest_ = 0.0, waiting_ = 0.0;
  bool lit_ = false, engaged_ = false;
};

}  // namespace aero
