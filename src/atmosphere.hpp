// What a few hundred metres of air do to a sound.
#pragma once

#include <array>
#include <span>

#include "dsp.hpp"

namespace aero {

// Pure-tone atmospheric absorption in dB per metre, ISO 9613-1:1993.
inline double airAbsorptionDbPerMetre(double hz, double celsius = 15.0, double humidityPercent = 60.0) {
  const double t = celsius + 273.15;
  const double relative = t / 293.15;
  const double saturation = std::pow(10.0, -6.8346 * std::pow(273.16 / t, 1.261) + 4.6151);
  const double h = humidityPercent * saturation;  // molar concentration of water vapour, %
  const double oxygen = 24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h);
  const double nitrogen = std::pow(relative, -0.5) * (9.0 + 280.0 * h * std::exp(-4.170 * (std::pow(relative, -1.0 / 3.0) - 1.0)));
  const double f2 = hz * hz;
  return 8.686 * f2 *
         (1.84e-11 * std::sqrt(relative) +
          std::pow(relative, -2.5) * (0.01275 * std::exp(-2239.1 / t) / (oxygen + f2 / oxygen) +
                                      0.1068 * std::exp(-3352.0 / t) / (nitrogen + f2 / nitrogen)));
}

// Linear-phase FIR that applies the absorption of a slowly changing path length.
class AirFilter {
 public:
  static constexpr int kTaps = 63;

  // Call once per block; the coefficients glide to their new values.
  void setDistance(double metres) {
    gliding_ = !primed_ || std::abs(metres - designed_) >= 0.02 * designed_ + 0.5;
    if (!gliding_) return;
    designed_ = metres;
    static const auto absorption = [] {
      std::array<double, kGrid> a{};
      for (int k = 0; k < kGrid; ++k) a[k] = airAbsorptionDbPerMetre((k + 0.5) * 0.5 * kSampleRate / kGrid);
      return a;
    }();
    std::array<double, kGrid> gain;
    for (int k = 0; k < kGrid; ++k) gain[k] = dbToGain(-absorption[k] * metres);
    for (int i = 0; i <= kHalf; ++i) {
      double sum = 0.0;
      for (int k = 0; k < kGrid; ++k) sum += gain[k] * cosine(i, k);
      const double window = (0.5 + 0.5 * std::cos(kPi * i / (kHalf + 1))) * (i == 0 ? 0.5 : 1.0);  // process() takes the middle twice
      const double target = sum / kGrid * window;
      if (!primed_) taps_[i] = target;
      step_[i] = (target - taps_[i]) / kBlock;
    }
    primed_ = true;
  }

  Block process(const Block& x) {
    std::copy(x.begin(), x.end(), line_.begin() + kTaps - 1);
    Block out{};
    for (int i = 0; i <= kHalf; ++i) {
      const double *before = &line_[kHalf - i], *after = &line_[kHalf + i], tap = taps_[i], step = step_[i];
      if (gliding_) {
        for (std::size_t n = 0; n < kBlock; ++n) out[n] += (tap + static_cast<double>(n + 1) * step) * (before[n] + after[n]);
        taps_[i] += kBlock * step;
      } else {
        for (std::size_t n = 0; n < kBlock; ++n) out[n] += tap * (before[n] + after[n]);
      }
    }
    std::copy(line_.end() - (kTaps - 1), line_.end(), line_.begin());
    return out;
  }

 private:
  static constexpr int kHalf = kTaps / 2;
  static constexpr int kGrid = 96;
  static double cosine(int i, int k) {
    static const auto table = [] {
      std::array<std::array<double, kGrid>, kHalf + 1> t{};
      for (int a = 0; a <= kHalf; ++a)
        for (int b = 0; b < kGrid; ++b) t[a][b] = std::cos(kPi * a * (b + 0.5) / kGrid);
      return t;
    }();
    return table[i][k];
  }

  std::array<double, kHalf + 1> taps_{}, step_{};
  std::array<double, kTaps - 1 + kBlock> line_{};  // the last input, oldest first
  double designed_ = 0.0;
  bool primed_ = false, gliding_ = false;
};

}  // namespace aero
