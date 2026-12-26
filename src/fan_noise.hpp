// Noise of a fan, or of the front stage of a compressor.
//
// Levels come from Heidmann's correlation (NASA TM X-71763), which needs only
// the mass flow, the temperature rise and the blade tip Mach number, less the
// reductions later work found necessary for modern lined nacelles.
#pragma once

#include <vector>

#include "dsp.hpp"

namespace aero {

struct FanSpec {
  int blades = 24;
  double diameter = 1.55;        // m
  double massFlow = 355.0;       // kg/s at 100 % speed
  double temperatureRise = 45.0; // K across the stage at 100 % speed
  int stators = 0;               // outlet guide vanes; 0 = unknown, no cut-off applied
  double spacing = 200.0;        // gap to the stator, % of rotor chord; old engines are tight
  double lining = 5.0;           // dB of acoustic treatment; buzz-saw loses twice that
  double bypassDuct = 1.0;       // 0 if the stage has no duct opening to the rear
  bool inletGuideVanes = false;  // ahead of the rotor: they break up the buzz-saw
  double bladeScatter = 0.15;    // how far the blades' shocks stand off their places, blade pitches RMS (in strength: a third as much)
  double buzzLining = 0.0;       // dB more taken off the buzz-saw by a splice-free intake liner, or less by a poor one
  double idleToneDb = 0.0;       // first rotor against the correlation at low speed, where the rows behind it lead
  double ingestionDb = 0.0;      // blade-passing tone gained at ground idle, see update()
};

// Heidmann's peak levels, dB at 1 m on the axis of each beam. The spectrum
// functions F1 depend on the relative tip Mach number now and at design speed.
struct FanLevels {
  double inletBroadband, aftBroadband;  // overall
  double inletTone, aftTone;            // blade-passing fundamental
  double buzz;                          // overall, zero-ish while subsonic
};
FanLevels fanLevels(const FanSpec& spec, double speedFraction, double tipMach, double designTipMach);

// Beam patterns of sound leaving the front and the back of a duct, amplitude
// factor against the angle from the intake axis in degrees.
double inletBeam(double angle);
double aftBeam(double angle);
double buzzBeam(double angle);

// Rotor wakes striking the stator only make noise outside the duct if the
// resulting pressure pattern spins faster than sound (Tyler & Sofrin).
bool fanToneCutOn(int blades, int stators, int harmonic, double tipMach);

class FanNoise {
 public:
  FanNoise(const FanSpec& spec, double ratedHz, Rng& rng);

  void update(double shaftHz, double angle, double flightMach, Rng& rng);  // once per block
  void addTones(Block& out, const Block& shaftAngle) const;
  double tick(Rng& rng) { return noise_.tick(rng) * noiseLevel_.tick(); }  // the broadband rest

  static double relativeTipMach(const FanSpec& spec, double shaftHz, double fraction, double flightMach);

 private:
  struct Tone {  // a harmonic of blade passing
    int harmonic = 0;
    double phase = 0.0;
    Drift real, imag;
  };
  // Buzz-saw orders of one revolution at one tip speed, unit RMS in total.
  struct Comb {
    std::vector<double> real, imag;
  };
  struct Order {
    double late = 0.0;  // how late the air makes it, unit variance
    Drift breath;
  };
  Comb combAt(double tipMach) const;
  void updateBuzz(double level, double shaftHz, double tipMach, Rng& rng);

  FanSpec spec_;
  double ratedHz_;
  double designTipMach_;
  std::vector<Tone> tones_;
  std::vector<double> strength_, offset_;  // blade by blade
  std::vector<Comb> combs_;                // from sonic tips upwards
  std::vector<Order> orders_;              // first, second, ... of shaft speed
  Overtones buzz_, passing_;               // of the shaft, and of the blade passing
  double sawing_ = 0.0;  // level of the buzz-saw, Pa
  bool buzzing_ = false;
  BandNoise noise_;
  Ramp noiseLevel_;
};

}  // namespace aero
