// One-dimensional hot-gas duct: exhaust runners, collectors, tail pipes.
#pragma once

#include "dsp.hpp"

namespace aero {

inline constexpr double kGasR = 287.0;  // J/(kg K)
inline constexpr double kGamma = 1.33;  // burnt gas, close enough for the charge

// Lossy one-dimensional duct carrying a right- and a left-going pressure wave.
// Strong forward waves travel faster at their crests, so blow-down pulses
// steepen into shocks on the way out. That is where the bark comes from.
class Duct {
 public:
  Duct(double length, double diameter)
      : length_(length), area_(kPi / 4.0 * diameter * diameter), forward_(length / 300.0 * kSampleRate + 8), backward_(length / 300.0 * kSampleRate + 8) {
    // Wall friction and heat loss grow with length and shrink with bore.
    const double cutoff = 9000.0 * std::sqrt(diameter / 0.05) / (0.4 + length);
    lossForward_.setCutoff(cutoff);
    lossBackward_.setCutoff(cutoff);
    keep_ = std::exp(-0.05 * length * 0.05 / diameter);
  }

  void setGas(double soundSpeed, double density) {
    delay_ = length_ / soundSpeed * kSampleRate;
    steepening_ = 0.5 * (kGamma + 1.0) / (density * soundSpeed * soundSpeed);
    impedance_ = soundSpeed / area_;
  }

  void listen() {
    const double lag = delay_ / (1.0 + std::clamp(steepening_ * crest_, -0.35, 0.6));
    crest_ = forward_.read(lag);
    atFar = keep_ * lossForward_.low(crest_);
    atNear = keep_ * lossBackward_.low(backward_.read(delay_));
  }
  void sendForward(double p) { forward_.push(p); }
  void sendBackward(double p) { backward_.push(p); }
  double area() const { return area_; }
  double impedance() const { return impedance_; }  // Pa per kg/s

  double atFar = 0.0;   // wave arriving at the outlet end
  double atNear = 0.0;  // wave arriving back at the valve end

 private:
  double length_, area_;
  DelayLine forward_, backward_;
  OnePole lossForward_, lossBackward_;
  double keep_ = 1.0, delay_ = 8.0, steepening_ = 0.0, impedance_ = 1.0, crest_ = 0.0;
};

}  // namespace aero
