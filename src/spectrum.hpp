// FFT and the handful of measurements used by the tests, the `analyze`
// command and the live spectrum display.
#pragma once

#include <complex>
#include <span>
#include <vector>

namespace aero {

// In-place radix-2 FFT. Size must be a power of two.
void fft(std::vector<std::complex<double>>& data);

struct Spectrum {
  double binHz = 0.0;
  std::vector<double> power;  // mean-square per bin; sums to the signal's variance

  double bandPower(double loHz, double hiHz) const;
  double totalPower() const { return bandPower(0.0, 1e9); }
  // Strongest bin within the range, refined by parabolic interpolation.
  double peakHz(double loHz, double hiHz) const;
  // How far the strongest bin near `hz` stands above the median of its surroundings.
  double prominenceDb(double hz, double toleranceHz) const;
};

// Welch average with Hann windows and 50 % overlap.
Spectrum analyze(std::span<const double> signal, std::size_t fftSize = 16384);

struct SignalStats {
  double rms = 0, peak = 0, crestDb = 0, skewness = 0, kurtosis = 0;
};
SignalStats measure(std::span<const double> signal);

// Overall A-weighted mean square of a spectrum (IEC 61672 curve).
double aWeightedPower(const Spectrum& spectrum);
double aWeightingDb(double hz);

inline constexpr int kOctaves = 9;
double octaveCentre(int index);  // 31.5 Hz .. 8 kHz

}  // namespace aero
