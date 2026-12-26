// Noise of a jet mixing with the air around it.
//
// Level and directivity follow Stone's correlation; the spectrum follows the
// two similarity spectra of Tam, Golebiowski & Seiner (1996): coherent
// large-scale turbulence that beams a peaky roar to the rear, and fine-scale
// turbulence that hisses broadly in every other direction. The loudest jets are
// then passed through a weak-shock solver, because that is what crackle is.
#pragma once

#include <array>

#include "dsp.hpp"

namespace aero {

struct JetStream {
  double diameter = 0.7;    // m
  double velocity = 450.0;  // m/s at full power
  double temperature = 800; // K static, sets density
};

// Similarity spectra, dB of power spectral density relative to the peak.
double tamLargeScaleDb(double frequencyOverPeak);
double tamFineScaleDb(double frequencyOverPeak);

// Overall level of mixing noise, dB re 20 uPa at 1 m, `angle` degrees from the
// intake axis. `outside` is the speed of the air the jet is shearing against.
double jetMixingDb(const JetStream& jet, double velocity, double outside, double angle);

// White noise shaped to one of the similarity spectra; unit RMS.
class SimilarityNoise {
 public:
  enum class Shape { LargeScale, FineScale };
  explicit SimilarityNoise(Shape shape) : shape_(shape) { setPeak(100.0); }
  void setPeak(double hz);
  double tick(Rng& rng);

 private:
  Shape shape_;
  double gain_ = 1.0;
  Shelf a_, b_, c_, d_;
  Svf resonance_;
};

// Finite-amplitude propagation: compressions travel faster than rarefactions,
// so a loud random wave leans over into a train of little shocks. The scene lets
// this happen on the way to the listener, after the air has taken its share of
// the treble, or the shocks would be dull before they arrive.
//
// How far one pascal-metre (pressure at 1 m) gets ahead of the small-signal wave
// on its way out, in samples.
double steepeningPerPascal(double fromMetres, double toMetres);

// Solves the lossless Burgers equation with a cascade of Godunov steps, in
// pascal-metres. Single precision keeps it cheap. No step feeds back into an
// earlier one, so each can work through a whole block before the next begins.
class ShockFormer {
 public:
  static constexpr int kStages = 64;  // also its delay in samples
  void set(double advance, double rms) {
    constexpr double kPeak = 5.0, kCourant = 0.95;  // rms units; the cascade is stable below one
    perStage_ = static_cast<float>(std::min(kCourant / (kPeak * std::max(rms, 1.0)), advance / kStages));
    // Cut off only what would break that: a bang out of silence is many rms high.
    peak_ = static_cast<float>(kCourant / std::max<double>(perStage_, 1e-9));
  }
  void process(Block& p, double metres) {  // pascals, `metres` from the source
    std::array<float, kBlock> v;
    // 1e-10 Pa is nothing to the ear; its square is still a normal number in single precision.
    for (std::size_t n = 0; n < kBlock; ++n) v[n] = -std::clamp(static_cast<float>(flushed(p[n] * metres, 1e-10)), -peak_, peak_);
    const float perStage = perStage_;
    for (Stage& s : stages_) {  // the whole block goes through one stage after the other
      float held = s.held, before = s.flux;
      for (float& value : v) {
        const float ahead = value;
        // Twice max(held, 0) and min(ahead, 0). Written so, g++ makes vectors of it as well.
        const float up = held + std::abs(held), down = ahead - std::abs(ahead);
        const float flux = 0.125F * std::max(up * up, down * down);
        value = held - perStage * (flux - before);
        before = flux;
        held = ahead;
      }
      s = {held, before};
    }
    for (std::size_t n = 0; n < kBlock; ++n) p[n] = -v[n] / metres;
  }

 private:
  struct Stage {
    float held = 0.0F, flux = 0.0F;
  };
  std::array<Stage, kStages> stages_{};
  float peak_ = 1.0F, perStage_ = 0.0F;
};

class JetNoise {
 public:
  JetNoise(const JetStream& atFullPower, double reheatVelocity, Rng& rng);

  struct State {
    JetStream stream;      // diameter, current velocity, temperature
    double outside = 0.0;  // m/s, flight speed or surrounding bypass stream
    double angle = 90.0;   // degrees from the intake axis
    double shock = 0.0;    // 0..1, how badly the nozzle is under-expanded
  };
  void update(const State& state, Rng& rng);
  double tick(Rng& rng);
  bool crackles() const { return crackles_; }  // fast enough to form shocks on the way

 private:
  bool crackles_;
  double rms_ = 1.0;
  Drift swell_;
  SimilarityNoise large_{SimilarityNoise::Shape::LargeScale};
  SimilarityNoise fine_{SimilarityNoise::Shape::FineScale};
  BandNoise shockCells_;
  Ramp largeLevel_, fineLevel_, shockLevel_;
};

}  // namespace aero
