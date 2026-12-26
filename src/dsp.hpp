// Signal-processing building blocks shared by every engine model.
//
// Everything runs at one fixed rate (48 kHz) in double precision. All random
// numbers come from our own generator, so a seed means the same engine with
// every compiler and standard library.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace aero {

// While alive, results too small for a normal double become zero. Filters
// ringing down after a shutdown would otherwise crawl through denormal numbers,
// which many processors handle dozens of times slower.
class FlushDenormals {
 public:
#if defined(__SSE2__) || defined(_M_X64)
  static constexpr bool kWorks = true;
  FlushDenormals() : saved_(_mm_getcsr()) { _mm_setcsr(saved_ | 0x8040u); }
  ~FlushDenormals() { _mm_setcsr(saved_); }

 private:
  unsigned saved_;
#elif defined(__aarch64__)
  static constexpr bool kWorks = true;
  FlushDenormals() {
    asm volatile("mrs %0, fpcr" : "=r"(saved_));
    asm volatile("msr fpcr, %0" : : "r"(saved_ | (1ull << 24)));
  }
  ~FlushDenormals() { asm volatile("msr fpcr, %0" : : "r"(saved_)); }

 private:
  unsigned long long saved_ = 0;
#else
  static constexpr bool kWorks = false;
  FlushDenormals() {}
  ~FlushDenormals() {}
#endif

 public:
  FlushDenormals(const FlushDenormals&) = delete;
  FlushDenormals& operator=(const FlushDenormals&) = delete;
};

// WebAssembly has no such switch. There, whatever dies away sample by sample has to
// pass through here on its way round, or a silent engine costs ten times as much as a
// running one. Where the switch works, this does nothing and costs nothing.
inline double flushed(double x, double least = 1e-30) {
  if constexpr (FlushDenormals::kWorks) return x;
  else return std::abs(x) < least ? 0.0 : x;
}

inline constexpr double kSampleRate = 48000.0;
inline constexpr double kDt = 1.0 / kSampleRate;
inline constexpr int kBlock = 64;  // control-rate granularity, 1.33 ms
inline constexpr double kPi = std::numbers::pi;
inline constexpr double kTwoPi = 2.0 * std::numbers::pi;

inline constexpr double kAirDensity = 1.204;  // kg/m^3 at 20 C
inline constexpr double kSoundSpeed = 343.2;  // m/s at 20 C
inline constexpr double kAtmosphere = 101325.0;

constexpr double square(double x) { return x * x; }
constexpr double lerp(double a, double b, double t) { return a + (b - a) * t; }
constexpr double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
constexpr double smoothstep(double edge0, double edge1, double x) {
  const double t = clamp01((x - edge0) / (edge1 - edge0));
  return t * t * (3.0 - 2.0 * t);
}
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double splToPa(double db) { return 2e-5 * std::pow(10.0, db / 20.0); }  // dB re 20 uPa, RMS
inline double gainToDb(double g) { return 20.0 * std::log10(std::max(g, 1e-12)); }

// Coefficient for a one-pole smoother with the given time constant.
inline double smoothingCoeff(double seconds, double dt = kDt) {
  return seconds <= 0.0 ? 1.0 : 1.0 - std::exp(-dt / seconds);
}

// Bessel functions of the first kind, integer order. std::cyl_bessel_j is
// missing from libc++, so run Miller's recurrence: start well above the order
// wanted with an arbitrary tiny value, recur downwards, where the true solution
// swamps every error, and scale by the identity J0 + 2 J2 + 2 J4 + ... = 1.
// Each step has to wait for the one before, and meanwhile the processor can do the
// same for other arguments: eight take hardly longer than one.
//
// Fills rows[i] with the order first + i of every argument. None may be negative.
template <std::size_t N>
void besselRows(int first, const std::array<double, N>& x, std::span<std::array<double, N>> rows) {
  const int last = first + static_cast<int>(rows.size()) - 1;
  const double reach = std::max(static_cast<double>(last), *std::max_element(x.begin(), x.end()));
  std::array<double, N> above{}, here, sum{}, slope;
  here.fill(1e-30);
  for (std::size_t i = 0; i < N; ++i) slope[i] = 2.0 / std::max(x[i], 1e-9);
  for (int k = 2 * static_cast<int>(0.5 * (reach + 12.0 + 7.0 * std::cbrt(reach))); k > 0; --k) {
    if (k >= first && k <= last) rows[static_cast<std::size_t>(k - first)] = here;
    for (std::size_t i = 0; i < N; ++i) {
      if (k % 2 == 0) sum[i] += 2.0 * here[i];
      const double below = k * slope[i] * here[i] - above[i];
      above[i] = here[i];
      here[i] = below;
    }
    if (k % 8 != 0) continue;
    for (std::size_t i = 0; i < N; ++i) {
      if (std::abs(here[i]) < 1e200) continue;
      above[i] *= 1e-200, here[i] *= 1e-200, sum[i] *= 1e-200;
      for (int up = std::max(k, first); up <= last; ++up) rows[static_cast<std::size_t>(up - first)][i] *= 1e-200;
    }
  }
  if (first == 0) rows[0] = here;
  for (std::size_t i = 0; i < N; ++i) sum[i] = x[i] < 1e-9 ? 0.0 : 1.0 / (sum[i] + here[i]);
  for (auto& row : rows)
    for (std::size_t i = 0; i < N; ++i) row[i] *= sum[i];
  for (std::size_t i = 0; i < N; ++i)
    if (first == 0 && x[i] < 1e-9) rows[0][i] = 1.0;  // and all others are 0
}

inline double besselJ(int order, double x) {
  std::array<std::array<double, 1>, 1> row{};
  besselRows<1>(std::abs(order), {std::abs(x)}, row);
  return (order < 0) != (x < 0.0) && order % 2 != 0 ? -row[0][0] : row[0][0];
}

// ---------------------------------------------------------------- randomness

class Rng {  // the PCG32 algorithm of M. E. O'Neill, pcg-random.org
 public:
  explicit Rng(std::uint64_t seed = 1) {
    next();
    state_ += seed * 0x9E3779B97F4A7C15ULL;
    next();
  }

  std::uint32_t next() {
    const std::uint64_t old = state_;
    state_ = old * 6364136223846793005ULL + 0xDA3E39CB94B95BDBULL;
    const auto xorshifted = static_cast<std::uint32_t>(((old >> 18U) ^ old) >> 27U);
    return std::rotr(xorshifted, static_cast<int>(old >> 59U));
  }

  double uniform() { return next() * (1.0 / 4294967296.0); }           // [0, 1)
  double bipolar() { return static_cast<std::int32_t>(next()) * (1.0 / 2147483648.0); }  // [-1, 1)
  double range(double lo, double hi) { return lo + (hi - lo) * uniform(); }
  bool chance(double probability) { return uniform() < probability; }

  double gauss() {  // unit variance, Marsaglia polar method
    if (hasSpare_) {
      hasSpare_ = false;
      return spare_;
    }
    double u = 0.0;
    double v = 0.0;
    double s = 0.0;
    do {
      u = bipolar();
      v = bipolar();
      s = u * u + v * v;
    } while (s >= 1.0 || s == 0.0);
    const double k = std::sqrt(-2.0 * std::log(s) / s);
    spare_ = v * k;
    hasSpare_ = true;
    return u * k;
  }

  // White noise with unit variance and bounded peaks; far cheaper than gauss().
  double white() { return bipolar() * std::numbers::sqrt3; }

 private:
  std::uint64_t state_ = 0x853C49E6748FEA9BULL;
  double spare_ = 0.0;
  bool hasSpare_ = false;
};

// ------------------------------------------------------------------- filters

class OnePole {  // low-pass; high() returns the complement
 public:
  explicit OnePole(double cutoffHz = 1000.0) { setCutoff(cutoffHz); }
  void setCutoff(double hz) {
    a_ = 1.0 - std::exp(-kTwoPi * std::clamp(hz, 0.001, 0.49 * kSampleRate) * kDt);
  }
  double low(double x) { return y_ = flushed(y_ + a_ * (x - y_)); }
  double high(double x) { return x - low(x); }
  double value() const { return y_; }

 private:
  double a_ = 1.0;
  double y_ = 0.0;
};

// First-order section (1 + s/zero) / (1 + s/pole), trapezoidal integration.
// Handy for fitting measured spectra: slopes in between 6 dB steps come from
// staggering a few of these.
class Shelf {
 public:
  void set(double zeroHz, double poleHz) { configure(poleHz, 1.0, poleHz / zeroHz); }
  void highpass(double hz) { configure(hz, 0.0, 1.0); }
  void lowpass(double hz) { configure(hz, 1.0, 0.0); }
  double process(double x) {
    const double v = (x - state_) * k_;
    const double low = v + state_;
    state_ = flushed(low + v);
    return lowGain_ * low + highGain_ * (x - low);
  }

 private:
  void configure(double hz, double lowGain, double highGain) {
    const double g = std::tan(kPi * std::clamp(hz, 0.05, 0.45 * kSampleRate) * kDt);
    k_ = g / (1.0 + g);
    lowGain_ = lowGain;
    highGain_ = highGain;
  }
  double k_ = 0.5, lowGain_ = 1.0, highGain_ = 0.0, state_ = 0.0;
};

class Biquad {  // transposed direct form II, RBJ cookbook designs
 public:
  double process(double x) {
    const double y = b0_ * x + z1_;
    z1_ = flushed(b1_ * x - a1_ * y + z2_);
    z2_ = flushed(b2_ * x - a2_ * y);
    return y;
  }

  void lowpass(double hz, double q = std::numbers::sqrt2 / 2) {
    const Design d(hz, q);
    set((1 - d.cs) / 2, 1 - d.cs, (1 - d.cs) / 2, 1 + d.alpha, -2 * d.cs, 1 - d.alpha);
  }
  void highpass(double hz, double q = std::numbers::sqrt2 / 2) {
    const Design d(hz, q);
    set((1 + d.cs) / 2, -(1 + d.cs), (1 + d.cs) / 2, 1 + d.alpha, -2 * d.cs, 1 - d.alpha);
  }
  void bandpass(double hz, double q) {  // unity gain at the centre
    const Design d(hz, q);
    set(d.alpha, 0, -d.alpha, 1 + d.alpha, -2 * d.cs, 1 - d.alpha);
  }
  void peak(double hz, double q, double gainDb) {
    const Design d(hz, q);
    const double a = std::pow(10.0, gainDb / 40.0);
    set(1 + d.alpha * a, -2 * d.cs, 1 - d.alpha * a, 1 + d.alpha / a, -2 * d.cs, 1 - d.alpha / a);
  }

 private:
  struct Design {
    double cs, alpha;
    Design(double hz, double q) {
      const double w = kTwoPi * std::clamp(hz, 1.0, 0.49 * kSampleRate) * kDt;
      cs = std::cos(w);
      alpha = std::sin(w) / (2.0 * q);
    }
  };
  void set(double b0, double b1, double b2, double a0, double a1, double a2) {
    b0_ = b0 / a0, b1_ = b1 / a0, b2_ = b2 / a0, a1_ = a1 / a0, a2_ = a2 / a0;
  }
  double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
  double z1_ = 0, z2_ = 0;
};

// Topology-preserving state-variable filter: safe to retune at audio rate,
// which is what flow-dependent noise needs.
class Svf {
 public:
  void set(double hz, double q) {
    g_ = std::tan(kPi * std::clamp(hz, 5.0, 0.45 * kSampleRate) * kDt);
    k_ = 1.0 / q;
    norm_ = 1.0 / (1.0 + g_ * (g_ + k_));
  }
  double bandpass(double x) {  // unity gain at the centre
    step(x);
    return k_ * band_;
  }
  double lowpass(double x) {
    step(x);
    ic1_ = flushed(ic1_), ic2_ = flushed(ic2_);  // unlike the band-pass it is fed more than noise
    return low_;
  }

 private:
  void step(double x) {
    const double v3 = x - ic2_;
    band_ = norm_ * (ic1_ + g_ * v3);
    low_ = ic2_ + g_ * band_;
    ic1_ = 2.0 * band_ - ic1_;
    ic2_ = 2.0 * low_ - ic2_;
  }
  double g_ = 0.1, k_ = 1.0, norm_ = 0.9;
  double ic1_ = 0, ic2_ = 0, band_ = 0, low_ = 0;
};

// Band of noise with unit RMS whatever its centre frequency and width, so that
// source levels can be stated in pascals and stay true as the band moves.
class BandNoise {
 public:
  void set(double hz, double q) {
    filter_.set(hz, q);
    norm_ = std::sqrt(kSampleRate * q / (kPi * std::clamp(hz, 5.0, 0.35 * kSampleRate)));
  }
  double tick(Rng& rng) { return norm_ * filter_.bandpass(rng.white()); }

 private:
  Svf filter_;
  double norm_ = 1.0;
};

// Slowly wandering random value: zero mean, unit variance, band-limited to
// about `hz`. Advanced once per control block. Drives every "nothing in nature
// holds still" modulation (haystacking, scintillation, blade loading).
class Drift {
 public:
  Drift() = default;
  Drift(double hz, Rng& rng) { set(hz), y1_ = rng.gauss(), y2_ = y1_; }
  void set(double hz) {
    a_ = 1.0 - std::exp(-kTwoPi * std::min(hz * kBlock * kDt, 0.4));
    // Two cascaded one-poles fed with white noise; undo their variance loss.
    const double p = 1.0 - a_;
    const double p2 = p * p;
    norm_ = 1.0 / std::sqrt(a_ * a_ * a_ * a_ * (1.0 + p2) / ((1.0 - p2) * (1.0 - p2) * (1.0 - p2)));
  }
  double step(Rng& rng) {
    y1_ += a_ * (rng.gauss() * norm_ - y1_);
    y2_ += a_ * (y1_ - y2_);
    return y2_;
  }
  double value() const { return y2_; }

 private:
  double a_ = 0.01, norm_ = 1.0, y1_ = 0.0, y2_ = 0.0;
};

// -------------------------------------------------------- a block at a time

// One control block of one signal. Loops that do the same to every sample of a
// block, or to a few of them side by side, become vector instructions.
using Block = std::array<double, kBlock>;
static_assert(kBlock % 16 == 0 && std::has_single_bit(static_cast<unsigned>(kBlock)), "cosSin() doubles its way to the end, and delay lines copy 16 at a time");

// Cosines and sines of a block of angles, within 1e-13 as long as they stay below a
// hundred turns. The library's cost several times as much. Here the two series run to
// a quarter of the angle only, which is then doubled twice.
inline void cosSin(const Block& angle, Block& cosine, Block& sine) {
  constexpr double kRound = 6755399441055744.0;  // 1.5 * 2^52: adding it leaves no room for a fraction
  for (std::size_t n = 0; n < kBlock; ++n) {
    const double turns = angle[n] * (1.0 / kTwoPi);
    const double x = (turns - ((turns + kRound) - kRound)) * (0.25 * kTwoPi), z = x * x;
    double c = 1.0 / 20922789888000.0, s = -1.0 / 1307674368000.0;  // 1 / 16!, 1 / 15!
    c = c * z - 1.0 / 87178291200.0, s = s * z + 1.0 / 6227020800.0;
    c = c * z + 1.0 / 479001600.0, s = s * z - 1.0 / 39916800.0;
    c = c * z - 1.0 / 3628800.0, s = s * z + 1.0 / 362880.0;
    c = c * z + 1.0 / 40320.0, s = s * z - 1.0 / 5040.0;
    c = c * z - 1.0 / 720.0, s = s * z + 1.0 / 120.0;
    c = c * z + 1.0 / 24.0, s = s * z - 1.0 / 6.0;
    c = (c * z - 0.5) * z + 1.0, s = (s * z + 1.0) * x;
    const double s2 = 2.0 * s * c, c2 = 1.0 - 2.0 * s * s;
    sine[n] = 2.0 * s2 * c2;
    cosine[n] = 1.0 - 2.0 * s2 * s2;
  }
}

// The same for an angle that grows by `step` from one sample to the next: the first
// 1, 2, 4 ... samples, turned by as many steps, are the next 1, 2, 4 ...
inline void cosSin(double first, double step, Block& cosine, Block& sine) {
  cosine[0] = std::cos(first), sine[0] = std::sin(first);
  double c = std::cos(step), s = std::sin(step);
  for (std::size_t done = 1; done < kBlock; done *= 2) {
    for (std::size_t n = 0; n < done; ++n) {
      cosine[done + n] = cosine[n] * c - sine[n] * s;
      sine[done + n] = sine[n] * c + cosine[n] * s;
    }
    s = 2.0 * s * c, c = 2.0 * c * c - 1.0;
  }
}

// Parameter that glides linearly across one control block.
class Ramp {
 public:
  Ramp() = default;
  explicit Ramp(double v) : value_(v), target_(v) {}
  void to(double target) {
    value_ = target_;
    target_ = target;
    step_ = (target_ - value_) / kBlock;
  }
  void jump(double v) { value_ = target_ = v, step_ = 0.0; }
  double tick() { return value_ += step_; }
  Block block() const {  // all of the next block at once
    Block out;
    for (std::size_t n = 0; n < kBlock; ++n) out[n] = value_ + static_cast<double>(n + 1) * step_;
    return out;
  }
  bool silent() const { return value_ == 0.0 && target_ == 0.0; }
  double target() const { return target_; }

 private:
  double value_ = 0.0, target_ = 0.0, step_ = 0.0;
};

// Overtones 1, 2, 3 ... of one turning angle, each with a cosine and a sine
// amplitude that glide across a block as a Ramp does. Clenshaw's recurrence adds
// them up from the top, two at a time for the whole block: that takes two
// multiplications for each, and no cosine but that of the angle itself.
class Overtones {
 public:
  explicit Overtones(std::size_t count = 0) : tones_(count + count % 2) {}

  // Call once per block; twice for a tone that is to start there.
  void to(std::size_t order, double cosAmp, double sinAmp) {
    Tone& t = tones_[order - 1];
    t.cosAmp += kBlock * t.cosStep, t.sinAmp += kBlock * t.sinStep;
    t.cosStep = (cosAmp - t.cosAmp) / kBlock, t.sinStep = (sinAmp - t.sinAmp) / kBlock;
  }

  void addTo(Block& out, const Block& cosine, const Block& sine) const {
    std::size_t top = tones_.size();
    while (top > 0 && tones_[top - 1].silent() && tones_[top - 2].silent()) top -= 2;
    if (top == 0) return;
    Block twice, along, c1{}, c2{}, s1{}, s2{};
    for (std::size_t n = 0; n < kBlock; ++n) twice[n] = 2.0 * cosine[n], along[n] = static_cast<double>(n + 1);
    for (std::size_t i = top; i > 0; i -= 2) {
      const Tone a = tones_[i - 1], b = tones_[i - 2];
      for (std::size_t n = 0; n < kBlock; ++n) {
        c2[n] = twice[n] * c1[n] + (a.cosAmp + along[n] * a.cosStep - c2[n]);
        c1[n] = twice[n] * c2[n] + (b.cosAmp + along[n] * b.cosStep - c1[n]);
      }
      for (std::size_t n = 0; n < kBlock; ++n) {
        s2[n] = twice[n] * s1[n] + (a.sinAmp + along[n] * a.sinStep - s2[n]);
        s1[n] = twice[n] * s2[n] + (b.sinAmp + along[n] * b.sinStep - s1[n]);
      }
    }
    for (std::size_t n = 0; n < kBlock; ++n) out[n] += c1[n] * cosine[n] - c2[n] + s1[n] * sine[n];
  }

 private:
  struct Tone {  // amplitudes at the start of the block, and their change per sample
    double cosAmp = 0.0, sinAmp = 0.0, cosStep = 0.0, sinStep = 0.0;
    bool silent() const { return cosAmp == 0.0 && sinAmp == 0.0 && cosStep == 0.0 && sinStep == 0.0; }
  };
  std::vector<Tone> tones_;
};

// --------------------------------------------------------------- delay lines

class DelayLine {
 public:
  explicit DelayLine(double maxSamples = 64.0)
      : mask_(std::bit_ceil(static_cast<std::size_t>(maxSamples) + 8) - 1),
        longest_(static_cast<double>(mask_) - 3.0),
        buffer_(mask_ + 1 + kRun, 0.0) {}

  void push(double x) {
    const std::size_t place = ++head_ & mask_;
    buffer_[place] = x;
    if (place < kRun) buffer_[mask_ + 1 + place] = x;
  }

  // Cubic Hermite interpolation. delay = 0 is the newest sample.
  double read(double delay) const {
    const double d = std::clamp(delay, 1.0, longest_);
    const int whole = static_cast<int>(d);
    const double f = d - whole;
    const double* x = run(static_cast<std::size_t>(whole + 2));
    const double xm1 = x[3], x0 = x[2], x1 = x[1], x2 = x[0];
    const double c1 = 0.5 * (x1 - xm1);
    const double c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2;
    const double c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
  }

  double at(std::size_t delay) const { return buffer_[(head_ - delay) & mask_]; }
  // The sample `delay` ago and those that followed it, up to kRun of them in one piece.
  const double* run(std::size_t delay) const { return &buffer_[(head_ - delay) & mask_]; }

  // A block at a time. `last` returns the block that was the newest `delay` samples ago.
  void push(const Block& x) {
    for (const double v : x) push(v);
  }
  Block last(std::size_t delay) const {
    Block out;
    for (std::size_t n = 0; n < kBlock; n += kRun) std::copy_n(run(delay + kBlock - 1 - n), kRun, &out[n]);
    return out;
  }
  std::size_t capacity() const { return mask_ + 1; }

 private:
  static constexpr std::size_t kRun = 16;  // samples repeated behind the end, so that a run need not wrap
  std::size_t mask_;
  double longest_;  // delay that can be read
  std::vector<double> buffer_;
  std::size_t head_ = 0;
};

// Windowed-sinc interpolator for the long, moving propagation delays. Cubic
// interpolation there would dull the treble by an amount that flickers with
// the fractional position; 16 taps keep it flat past 16 kHz.
class SincReader {
  static constexpr int kTaps = 16, kPhases = 256;
  using Rows = std::array<std::array<double, kTaps>, kPhases + 1>;

 public:
  // The sample that was the newest `delay[n]` samples ago, for a block of delays.
  static Block read(const DelayLine& line, const Block& delay) {
    const auto& table = Table::instance().rows;
    Block out;
    for (std::size_t n = 0; n < kBlock; ++n) out[n] = readOne(line, delay[n], table);
    return out;
  }

 private:
  static double readOne(const DelayLine& line, double delay, const Rows& table) {
    const double d = std::clamp(delay, static_cast<double>(kTaps), static_cast<double>(line.capacity()) - kTaps);
    const int whole = static_cast<int>(d);
    const double phase = (d - whole) * kPhases;
    const int row = static_cast<int>(phase);
    const double f = phase - row;
    const double *a = table[row].data(), *b = table[row + 1].data();
    const double* x = line.run(static_cast<std::size_t>(whole + kTaps / 2));  // oldest first, as in the table
    std::array<double, 4> sum{};
    for (int i = 0; i < kTaps; i += 4)
      for (int k = 0; k < 4; ++k) sum[k] += (a[i + k] + (b[i + k] - a[i + k]) * f) * x[i + k];
    return (sum[0] + sum[1]) + (sum[2] + sum[3]);
  }

  struct Table {
    Rows rows{};
    Table() {
      for (int p = 0; p <= kPhases; ++p) {
        double total = 0.0;
        for (int i = 0; i < kTaps; ++i) {
          const double x = i - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
          const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(kPi * 0.92 * x) / (kPi * 0.92 * x);
          const double w = std::abs(x) >= kTaps / 2.0 ? 0.0 : square(std::cos(kPi * x / kTaps));
          rows[p][kTaps - 1 - i] = sinc * w;
          total += sinc * w;
        }
        for (double& v : rows[p]) v /= total;
      }
    }
    static const Table& instance() {
      static const Table table;
      return table;
    }
  };
};

}  // namespace aero
