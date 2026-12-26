// Propeller and rotor noise.
//
// Tones are computed in the frequency domain from classical rotor acoustics and
// resynthesised on the instantaneous shaft phase. Blades are cut into strips:
//   * steady loading  - Gutin (1936), driven by the actual thrust and torque
//   * thickness       - Deming (1938), with Hanson's (1980) chordwise factors
//   * unsteady loading- blades cutting distorted inflow; what makes a prop on a
//                       parked aircraft growl instead of hum
//   * blade mismatch  - blades are never identical, which leaks energy into
//                       shaft orders that radiate far better than blade orders
//   * rotor-rotor interaction for contra-rotating pairs
// plus trailing-edge broadband noise that swishes at the blade rate.
#pragma once

#include <vector>

#include "dsp.hpp"
#include "engine.hpp"

namespace aero {

struct PropellerSpec {
  int blades = 2;
  double diameter = 1.9;        // m
  double chord = 0.15;          // m, representative chord of the outer blade
  double thickness = 0.10;      // thickness/chord of the outer blade
  double mismatch = 0.02;       // blade-to-blade loading scatter, relative
  double inflowDistortion = 0.2;  // strength of unsteady loading when parked; less on a slim nose (estimate)
  double broadband = 1.0;       // trim on trailing-edge noise
  bool contraRotating = false;  // two such rotors, back to back
  double whack = 0.0;           // 1: every blade hits the vortex of the one before, at the same places
};

struct PropellerState {
  double omega = 0.0;   // rad/s
  double thrust = 0.0;  // N, both rotors together if contra-rotating
  double torque = 0.0;  // N m, likewise
  double cosAxis = 0.0;  // cosine of the angle between thrust axis and listener
  double airspeed = 0.0;
};

class Propeller {
 public:
  Propeller(const PropellerSpec& spec, std::uint64_t seed);

  // Control-rate update; call once per block before rendering it.
  void update(const PropellerState& state);

  // Pressure at 1 m for the given shaft angles (radians, within a few turns).
  Block render(const Block& shaftAngle);

 private:
  static constexpr int kUpdateInterval = 12;  // blocks between Bessel evaluations

  struct Partial {
    int order = 0;
    bool bladeOrder = false;
    double fade = 1.0;                // the highest orders bow out gradually
    double meanCos = 0, meanSin = 0;  // blade geometry factor of this order
    std::array<double, 3> hitCos{}, hitSin{};  // blows at fixed places round the disc
    double together = 0;              // how much of it comes in one whack per blade
    double fixedShare = 0.5;          // of the unsteady part: fixed wakes against passing eddies
    double gustShare = 0.9;
    double steadyCos = 0, steadySin = 0, unsteady = 0, clash = 0;  // as last evaluated
    double smoothCos = 0, smoothSin = 0, smoothUnsteady = 0, smoothClash = 0;
  };

  struct Eddy {  // drawn into the disc, and cut by blade after blade until it is through
    double age = 0, life = 0;      // s
    double strength = 0;
    std::vector<float> shake;      // of the blade harmonics from the lowest it reaches on: cosine, sine, cosine ...
  };
  struct Swarm {  // of eddies of one size
    std::size_t lowest = 1;        // blade harmonic
    double life = 0.1;             // s, on average
    std::vector<double> reach;     // share in each harmonic from there on
    std::vector<Eddy> eddies;
  };

  struct Element {  // strip of blade
    double station = 0.8;  // fraction of tip radius
    double chord = 0.1;    // m
    double volume = 0;     // m^3, one blade
    double loadShare = 0;  // of total thrust and torque
  };

  void evaluatePartials(const PropellerState& state);
  void chopWakes(double mach);
  void moveEddies();
  bool changed(const PropellerState& state) const;

  PropellerSpec spec_;
  Rng rng_;
  std::vector<Partial> partials_;
  Overtones shaftTones_, bladeTones_;  // up to the last mismatch tone, and the blade harmonics from there on
  static constexpr std::size_t kElements = 8;
  std::array<Element, kElements> elements_{};  // from the root to the tip
  // Contra-rotating only, by blade harmonic: how strong a wake still is, and how
  // well chopping all of them radiates.
  std::vector<double> wakes_, chops_;
  std::vector<std::array<double, 8>> bessel_;
  std::array<Swarm, 5> swarms_{};  // each a third the size of the one before
  std::vector<float> gust_;        // what they do together, from blade harmonic 0 on
  PropellerState evaluated_;
  int blocksUntilUpdate_ = 0;
  bool primed_ = false;

  Drift rotorPhaseDrift_;
  double secondRotorPhase_ = 0.0;

  BandNoise swish_, chopped_;  // from the trailing edges, and from eddies cut to pieces
  OnePole blunt_;
  Ramp swishLevel_, choppedLevel_;
  // Loudness of the broadband round one blade passage, as a Fourier series.
  std::array<Ramp, 4> sweep_{};
  std::array<Drift, 3> hitDrift_;
};

}  // namespace aero
