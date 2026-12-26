#include "spectrum.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

#include "dsp.hpp"

namespace aero {

void fft(std::vector<std::complex<double>>& a) {
  const std::size_t n = a.size();
  if (!std::has_single_bit(n)) throw std::invalid_argument("FFT size must be a power of two");
  for (std::size_t i = 1, j = 0; i < n; ++i) {
    std::size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (std::size_t len = 2; len <= n; len <<= 1) {
    const std::complex<double> root = std::polar(1.0, -kTwoPi / static_cast<double>(len));
    std::vector<std::complex<double>> twiddle(len / 2);
    std::complex<double> w = 1.0;
    for (auto& t : twiddle) t = w, w *= root;
    for (std::size_t i = 0; i < n; i += len) {
      for (std::size_t k = 0; k < len / 2; ++k) {
        const auto u = a[i + k];
        const auto v = a[i + k + len / 2] * twiddle[k];
        a[i + k] = u + v;
        a[i + k + len / 2] = u - v;
      }
    }
  }
}

double Spectrum::bandPower(double lo, double hi) const {
  double sum = 0.0;
  for (std::size_t i = 1; i < power.size(); ++i) {
    const double f = static_cast<double>(i) * binHz;
    if (f >= lo && f < hi) sum += power[i];
  }
  return sum;
}

double Spectrum::peakHz(double lo, double hi) const {
  std::size_t best = 0;
  for (std::size_t i = 1; i + 1 < power.size(); ++i) {
    const double f = static_cast<double>(i) * binHz;
    if (f >= lo && f <= hi && (best == 0 || power[i] > power[best])) best = i;
  }
  if (best == 0) return 0.0;
  const double a = std::log(power[best - 1] + 1e-300), b = std::log(power[best] + 1e-300), c = std::log(power[best + 1] + 1e-300);
  const double curve = a - 2.0 * b + c;
  const double shift = curve < 0.0 ? std::clamp(0.5 * (a - c) / curve, -0.5, 0.5) : 0.0;
  return (static_cast<double>(best) + shift) * binHz;
}

double Spectrum::prominenceDb(double hz, double tolerance) const {
  const double at = peakHz(hz - tolerance, hz + tolerance);
  const auto centre = static_cast<std::ptrdiff_t>(std::lround(at / binHz));
  const auto span = std::max<std::ptrdiff_t>(12, std::lround(0.08 * at / binHz));
  std::vector<double> around;
  for (std::ptrdiff_t i = centre - span; i <= centre + span; ++i)
    if (i > 0 && i < static_cast<std::ptrdiff_t>(power.size()) && std::abs(i - centre) > 4) around.push_back(power[static_cast<std::size_t>(i)]);
  if (around.empty() || centre <= 0 || centre >= static_cast<std::ptrdiff_t>(power.size())) return 0.0;
  std::nth_element(around.begin(), around.begin() + static_cast<std::ptrdiff_t>(around.size() / 2), around.end());
  return 10.0 * std::log10((power[static_cast<std::size_t>(centre)] + 1e-300) / (around[around.size() / 2] + 1e-300));
}

Spectrum analyze(std::span<const double> x, std::size_t size) {
  while (size > x.size() && size > 256) size /= 2;
  Spectrum out;
  out.binHz = kSampleRate / static_cast<double>(size);
  out.power.assign(size / 2 + 1, 0.0);
  if (x.size() < size) return out;

  std::vector<double> window(size);
  double energy = 0.0;
  for (std::size_t i = 0; i < size; ++i) {
    window[i] = 0.5 - 0.5 * std::cos(kTwoPi * static_cast<double>(i) / static_cast<double>(size));
    energy += window[i] * window[i];
  }
  std::vector<std::complex<double>> buffer(size);
  int frames = 0;
  for (std::size_t start = 0; start + size <= x.size(); start += size / 2, ++frames) {
    for (std::size_t i = 0; i < size; ++i) buffer[i] = x[start + i] * window[i];
    fft(buffer);
    for (std::size_t i = 0; i <= size / 2; ++i) out.power[i] += std::norm(buffer[i]);
  }
  for (std::size_t i = 0; i <= size / 2; ++i) {
    const double sides = (i == 0 || i == size / 2) ? 1.0 : 2.0;
    out.power[i] *= sides / (energy * static_cast<double>(size) * frames);
  }
  return out;
}

SignalStats measure(std::span<const double> x) {
  SignalStats s;
  if (x.empty()) return s;
  double mean = 0.0;
  for (double v : x) mean += v / static_cast<double>(x.size());
  double m2 = 0, m3 = 0, m4 = 0;
  for (double v : x) {
    const double d = v - mean;
    m2 += d * d, m3 += d * d * d, m4 += d * d * d * d;
    s.peak = std::max(s.peak, std::abs(v));
  }
  const auto n = static_cast<double>(x.size());
  m2 /= n, m3 /= n, m4 /= n;
  s.rms = std::sqrt(m2);
  if (m2 > 0.0) {
    s.crestDb = gainToDb(s.peak / s.rms);
    s.skewness = m3 / std::pow(m2, 1.5);
    s.kurtosis = m4 / (m2 * m2);
  }
  return s;
}

double aWeightingDb(double f) {
  const double f2 = f * f;
  const double r = square(12194.0) * f2 * f2 /
                   ((f2 + square(20.6)) * std::sqrt((f2 + square(107.7)) * (f2 + square(737.9))) * (f2 + square(12194.0)));
  return gainToDb(r) + 2.0;
}

double aWeightedPower(const Spectrum& s) {
  double sum = 0.0;
  for (std::size_t i = 1; i < s.power.size(); ++i)
    sum += s.power[i] * std::pow(10.0, aWeightingDb(static_cast<double>(i) * s.binHz) / 10.0);
  return sum;
}

double octaveCentre(int index) { return 1000.0 * std::pow(2.0, index - 5); }

}  // namespace aero
