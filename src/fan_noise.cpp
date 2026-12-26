#include "fan_noise.hpp"

namespace aero {
namespace {

constexpr double kCombFrom = 1.0, kCombStep = 0.05;  // tip Mach numbers tabulated
constexpr int kTeeth = 3;                            // buzz-saw orders worked out, in blade counts

// Buzz-saw orders are locked to the metal, yet in four recorded engines the
// pattern of one turn is half forgotten eight turns later. Each order is a
// spinning pattern of its own, on its own way out against a gusty stream, and comes
// early or late by itself: a little in the bass, by half a cycle in the treble.
constexpr double kGust = 50e-6;     // s per metre of fan, RMS
constexpr double kMemory = 0.09;    // s
constexpr double kBreathing = 0.2;  // slow change of an order's strength, relative

struct BeamPoint {
  double angle, db;
};

template <std::size_t N>
double beam(const std::array<BeamPoint, N>& table, double angle) {
  if (angle <= table.front().angle) return dbToGain(table.front().db);
  for (std::size_t i = 1; i < N; ++i) {
    if (angle > table[i].angle) continue;
    const double t = (angle - table[i - 1].angle) / (table[i].angle - table[i - 1].angle);
    return dbToGain(lerp(table[i - 1].db, table[i].db, t));
  }
  return dbToGain(table.back().db);
}

double powerSum(double a, double b) { return 10.0 * std::log10(std::pow(10.0, a / 10.0) + std::pow(10.0, b / 10.0)); }

// Rising and falling straight lines in log Mach number, as Heidmann drew them.
double hump(double mach, double rise, double turn, double fall, double level) {
  return mach < turn ? rise * std::log10(mach) + 30.0 : level - fall * std::log10(mach);
}

// How fast the quickest pattern spins, as a multiple of what it takes to get out.
double cutOnMargin(int blades, int stators, int harmonic, double tipMach) {
  if (stators <= 0) return 2.0;
  const int n = harmonic * blades;
  double margin = 0.0;
  for (int k = 1; k * stators <= 2 * n + stators; ++k) margin = std::max(margin, n * tipMach / (1.05 * std::max(0.01, std::abs(1.0 * (n - k * stators)))));
  return margin;
}

}  // namespace

double inletBeam(double angle) {
  static constexpr std::array<BeamPoint, 8> table{{{0, -2}, {20, 0}, {40, 0}, {60, -4}, {80, -11}, {90, -15}, {110, -25}, {180, -32}}};
  return beam(table, angle);
}

double aftBeam(double angle) {
  static constexpr std::array<BeamPoint, 8> table{{{0, -30}, {50, -17}, {70, -10}, {90, -5}, {110, 0}, {130, 0}, {145, -5}, {170, -16}}};
  return beam(table, angle);
}

// Combination tones leave the intake sideways: the rotor-locked patterns that
// carry them only just propagate, and those radiate far off the axis (Heidmann).
// Past 130 degrees he has little to go by. There the exact solution for a spinning
// pattern leaving a duct (Homicz & Lordi), which agrees with him from 60 to 130,
// falls into a cone of silence around the axis.
double buzzBeam(double angle) {
  static constexpr std::array<BeamPoint, 14> table{{{0, -9.5}, {10, -8.5}, {20, -7}, {30, -5}, {40, -2}, {50, 0}, {60, 0}, {70, -3.5}, {80, -7.5}, {90, -9}, {130, -11}, {140, -17}, {150, -28}, {180, -40}}};
  return beam(table, angle);
}

FanLevels fanLevels(const FanSpec& spec, double fraction, double tipMach, double designTipMach) {
  const double n = std::max(fraction, 0.01);
  const double m = std::max(tipMach, 0.05);
  const double design = std::max(1.0, designTipMach);
  // Temperature rise goes with speed squared, mass flow with speed.
  const double base = 20.0 * std::log10(spec.temperatureRise * n * n / 0.555) + 10.0 * std::log10(spec.massFlow * n / 0.453) + 20.0 * std::log10(design);
  const double broadbandGap = -5.0 * std::log10(spec.spacing / 300.0);
  const double toneGap = 2.0 * broadbandGap;
  constexpr double kBandSum = 9.3;  // 1/3-octave peak to overall level, for his bell curve

  FanLevels out{};
  out.inletBroadband = base + broadbandGap + kBandSum + 58.5 - (m > 0.9 ? 50.0 * std::log10(m / 0.9) : 0.0) - 1.0 * spec.lining;
  out.aftBroadband = base + broadbandGap + kBandSum + 60.0 - (m > 1.0 ? 20.0 * std::log10(m) : 0.0) - 1.6 * spec.lining;
  const double rising = 60.5 + (m > 0.72 ? 50.0 * std::log10(m / 0.72) : 0.0);
  const double capped = 64.5 + 80.0 * std::log10(design / m);
  out.inletTone = base + toneGap + std::min(rising, capped) - spec.lining;
  out.aftTone = base + toneGap + 63.0 - (m > 1.0 ? 20.0 * std::log10(m) : 0.0) - 1.6 * spec.lining;
  const double half = hump(m, 785.68, 1.146, 49.62, 79.44);
  const double quarter = hump(m, 391.81, 1.322, 50.06, 83.57);
  const double eighth = hump(m, 199.20, 1.610, 49.89, 81.52);
  out.buzz = m > 1.0 ? base + powerSum(powerSum(half, quarter), eighth) - 2.0 * spec.lining - spec.buzzLining - (spec.inletGuideVanes ? 5.0 : 0.0) : 0.0;
  return out;
}

bool fanToneCutOn(int blades, int stators, int harmonic, double tipMach) { return cutOnMargin(blades, stators, harmonic, tipMach) >= 1.0; }

double FanNoise::relativeTipMach(const FanSpec& spec, double shaftHz, double fraction, double flightMach) {
  const double axial = std::max(flightMach, 0.50 * std::min(1.0, fraction));
  return std::hypot(kPi * spec.diameter * shaftHz / kSoundSpeed, axial);
}

FanNoise::FanNoise(const FanSpec& spec, double ratedHz, Rng& rng)
    : spec_(spec), ratedHz_(ratedHz), designTipMach_(relativeTipMach(spec, ratedHz, 1.0, 0.0)) {
  for (int h = 1; h < 5; ++h) {
    // Smeared by turbulence into bands a few hertz wide.
    const double width = 2.6 + 1.3 * h;
    tones_.push_back({.harmonic = h, .phase = rng.range(0.0, kTwoPi), .real = Drift(width, rng), .imag = Drift(width, rng)});
  }
  for (int n = 1; n <= kTeeth * spec.blades; ++n) orders_.push_back({.late = rng.gauss(), .breath = Drift(1.2, rng)});
  buzz_ = Overtones(orders_.size());
  passing_ = Overtones(tones_.size());
  // Another engine type must not saw to the same pattern just because the seed
  // is the same: blade errors get a generator of their own.
  Rng metal(rng.next() ^ (static_cast<std::uint64_t>(spec.blades) * 2654435761ULL + static_cast<std::uint64_t>(spec.diameter * 1000.0) * 40503ULL));
  for (int i = 0; i < spec.blades; ++i) {
    // More unequal in place than in strength: that puts the weight of the buzz at
    // half the blade-passing pitch and above, as in four recorded engines.
    strength_.push_back(1.0 + 0.33 * spec.bladeScatter * metal.gauss());
    offset_.push_back(std::clamp(spec.bladeScatter * metal.gauss(), -0.3, 0.3));
  }
  for (double m = kCombFrom; m < std::max(kCombFrom + 0.06, designTipMach_ + 0.15); m += kCombStep) combs_.push_back(combAt(m));
}

// Every blade of a supersonic fan pushes a shock up the intake. No two blades sit
// at quite the same angle, so the shocks start unequal; strong ones overtake weak
// ones on the way out, and a pattern that repeats once per blade turns into one
// that repeats once per revolution. This solves the weak-shock (Burgers) equation
// exactly, after Hopf and Lax, for one turn of the fan; distance is measured in
// units in which a wave of the initial strength gains one blade pitch.
FanNoise::Comb FanNoise::combAt(double tipMach) const {
  constexpr int kGrid = 1024;
  const int blades = spec_.blades;
  const double step = static_cast<double>(blades) / kGrid;  // blade pitches
  const double travelled = 0.5 + 4.0 * (tipMach - 1.0);  // fitted together with the blade errors
  // Potential of a row of unequal sawteeth.
  std::array<double, kGrid> wave;
  for (int i = 0; i < blades; ++i) {
    const auto n = static_cast<std::size_t>(i);
    const double from = i + offset_[n];
    const double to = i + 1 < blades ? i + 1 + offset_[n + 1] : blades + offset_[0];
    for (int k = static_cast<int>(std::ceil(from / step)); k * step < to; ++k)
      wave[static_cast<std::size_t>((k + kGrid) % kGrid)] = strength_[n] * (2.0 * (k * step - from) / (to - from) - 1.0);
  }
  double mean = 0.0;
  for (double v : wave) mean += v / kGrid;
  std::array<double, kGrid> potential;
  double sum = 0.0;
  for (std::size_t k = 0; k < kGrid; ++k) potential[k] = sum, sum += (wave[k] - mean) * step;
  const int reach = std::min(kGrid / 2 - 1, static_cast<int>((1.8 * travelled + 1.0) / step));
  int foot = -reach;
  for (int k = 0; k < kGrid; ++k) {
    // Characteristics never cross, so the search resumes where the last one ended.
    double least = 1e30;
    for (int j = std::max(foot - 1, -reach); j <= reach; ++j) {
      const double value = potential[static_cast<std::size_t>((k + j + kGrid) % kGrid)] + square(j * step) / (2.0 * travelled);
      if (value < least) least = value, foot = j;
    }
    wave[static_cast<std::size_t>(k)] = -foot * step / travelled;
  }

  // Patterns with few lobes spin too slowly for their girth and die out before
  // they reach the lip: that is why the growl starts around the fifth order.
  // Above blade passing the liner bites and the fronts are no longer quite steep.
  const double axial = 0.5;
  const double spin = std::sqrt(std::max(0.0, square(tipMach) - square(axial)));
  const double beta = std::sqrt(1.0 - square(axial));
  Comb out;
  double total = 0.0;
  for (int n = 1; n <= kTeeth * blades; ++n) {
    double re = 0.0, im = 0.0;
    if (n % blades != 0) {  // blade passing has a level of its own
      const double turn = kTwoPi * n / kGrid;
      double c = 1.0, s = 0.0;
      const double c1 = std::cos(turn), s1 = std::sin(turn);
      for (double v : wave) {
        re += v * c, im += v * s;
        const double next = c * c1 - s * s1;
        s = s * c1 + c * s1;
        c = next;
      }
      const double lobe = n + 0.809 * std::cbrt(n);  // first zero of J'n
      const double ratio = n * spin / (beta * lobe);
      const double loss = ratio < 1.0 ? std::max(0.25, std::exp(-0.5 * lobe / beta * std::sqrt(1.0 - ratio * ratio))) : std::min(1.0, static_cast<double>(blades) / n);
      re *= loss, im *= loss;
    }
    out.real.push_back(re), out.imag.push_back(-im);  // its front reaches the listener first
    total += 0.5 * (re * re + im * im);
  }
  const double unit = 1.0 / std::sqrt(total);
  for (double& v : out.real) v *= unit;
  for (double& v : out.imag) v *= unit;
  return out;
}

void FanNoise::updateBuzz(double level, double shaftHz, double tipMach, Rng& rng) {
  buzzing_ = level > 0.0 || sawing_ > 0.0;  // it takes a block to fade
  sawing_ = level;
  if (!buzzing_) return;
  const double place = std::clamp((tipMach - kCombFrom) / kCombStep, 0.0, static_cast<double>(combs_.size()) - 1.001);
  const auto row = static_cast<std::size_t>(place);
  const double t = place - static_cast<double>(row);
  const double kept = std::exp(-kBlock * kDt / kMemory), fresh = std::sqrt(1.0 - square(kept));
  const double turn = kTwoPi * shaftHz * kGust * spec_.diameter;
  Block angle{}, cosine, sine, amplitude;
  for (std::size_t i = 0; i < orders_.size(); ++i) {
    const std::size_t k = i % kBlock;
    if (k == 0) {
      for (std::size_t j = i; j < std::min(i + kBlock, orders_.size()); ++j) {
        Order& o = orders_[j];
        const double n = static_cast<double>(j + 1);
        o.late = kept * o.late + fresh * rng.white();
        amplitude[j - i] = n * shaftHz < 0.42 * kSampleRate ? level * (1.0 + kBreathing * o.breath.step(rng)) : 0.0;
        angle[j - i] = n * turn * o.late;
      }
      cosSin(angle, cosine, sine);
    }
    const double a = amplitude[k] * cosine[k], b = amplitude[k] * sine[k];
    const double re = lerp(combs_[row].real[i], combs_[row + 1].real[i], t), im = lerp(combs_[row].imag[i], combs_[row + 1].imag[i], t);
    buzz_.to(i + 1, a * re - b * im, a * im + b * re);
  }
}

void FanNoise::update(double shaftHz, double angle, double flightMach, Rng& rng) {
  const double fraction = shaftHz / ratedHz_;
  const double tipMach = relativeTipMach(spec_, shaftHz, fraction, flightMach);
  const FanLevels level = fanLevels(spec_, fraction, tipMach, designTipMach_);
  const double front = inletBeam(angle);
  const double back = aftBeam(angle) * spec_.bypassDuct;
  std::array<double, 5> modes{};
  for (int h = 1; h < 5; ++h) {
    // Not a switch: the speed is never quite steady, and a tone near its limit would chatter.
    const double margin = cutOnMargin(spec_.blades, spec_.stators, h, kPi * spec_.diameter * shaftHz / kSoundSpeed);
    modes[static_cast<std::size_t>(h)] = dbToGain(-8.0 * smoothstep(1.02, 0.98, margin));
  }

  const double sawing = splToPa(level.buzz) * buzzBeam(angle) * smoothstep(1.0, 1.10, tipMach);
  // A big intake close to the tarmac swallows a ground vortex, and every blade
  // slaps through it. That is the hum of a parked wide-body; it fades as the
  // fan speeds up and is gone once the aircraft moves.
  const double moving = clamp01(flightMach / 0.06);
  const double vortex = dbToGain(spec_.ingestionDb * smoothstep(0.65, 0.35, fraction) * (1.0 - moving));
  // On the stand any intake also draws in eddies stretched into long strings, and most
  // of Heidmann's tone ahead is the blades chopping those. In flight they are gone, and
  // 5 dB with them (flight clean-up, Kontos, Janardan & Gliebe); guide vanes stay.
  const double cleaned = spec_.inletGuideVanes ? 0.0 : 5.0 * moving;
  // Shocks that feed the buzz-saw are taken from the blade-passing tone.
  const double spent = spec_.inletGuideVanes ? 0.0 : 0.5 * smoothstep(1.10, 1.35, tipMach);
  const double inletTone = splToPa(level.inletTone + spec_.idleToneDb * smoothstep(0.90, 0.65, fraction) - cleaned) * front * std::numbers::sqrt2 * (1.0 - spent);
  const double aftTone = splToPa(level.aftTone) * back * std::numbers::sqrt2;

  // Harmonics are made behind the rotor, where its wakes strike the stator. Once the
  // blades run faster than sound, hardly any of it gets forward between them: in four
  // recordings of engines at high power the second harmonic lies 28 to 42 dB below the
  // buzz, lost among its lines. (The 18 dB are an estimate that does no more than that.)
  const double held = spec_.inletGuideVanes ? 1.0 : dbToGain(-18.0 * smoothstep(1.0, 1.3, tipMach));

  double scattered = 0.0;
  for (Tone& t : tones_) {
    // Second harmonic 6 dB down, then 3 dB each.
    const double hz = t.harmonic * spec_.blades * shaftHz;
    const double roll = (t.harmonic == 1 ? 1.0 : 0.5 * std::pow(0.708, t.harmonic - 2)) * modes[static_cast<std::size_t>(t.harmonic)];
    const double slap = t.harmonic == 1 ? vortex : std::pow(vortex, 0.3) * held;
    // Tones that leave with the bypass stream cross its turbulent edge, which hurries
    // and delays them by so many radians, RMS. What that takes from the line is strewn
    // to either side ("haystacking") and here joins the broadband noise. Estimate: an
    // edge a tenth of the fan across, with eddies a tenth as fast as the stream.
    const double shaken = hz * spec_.diameter * fraction / 6000.0;
    const double whole = std::exp(-0.5 * square(shaken));
    double amplitude = std::hypot(slap * inletTone, whole * aftTone) * roll;
    if (hz < 0.42 * kSampleRate) scattered += 0.5 * square(aftTone * roll) * (1.0 - square(whole));
    else amplitude = 0.0;
    const double cosAmp = amplitude * (0.40 * std::cos(t.phase) + 0.65 * t.real.step(rng));
    const double sinAmp = amplitude * (0.40 * std::sin(t.phase) + 0.65 * t.imag.step(rng));
    passing_.to(static_cast<std::size_t>(t.harmonic), cosAmp, sinAmp);
  }
  updateBuzz(sawing, shaftHz, tipMach, rng);
  noiseLevel_.to(std::hypot(splToPa(level.inletBroadband) * front, splToPa(level.aftBroadband) * back, std::sqrt(scattered)));
  // Heidmann's bell curve in 1/3 octaves peaks at 2.5 times blade passing. Those bands
  // widen with frequency; per hertz the same noise is strongest at 1.34 times, and
  // this filter follows the curve within a decibel for two octaves to either side.
  noise_.set(std::clamp(1.34 * spec_.blades * shaftHz, 120.0, 9000.0), 0.46);
}

void FanNoise::addTones(Block& out, const Block& shaftAngle) const {
  Block angle, cosine, sine;
  if (buzzing_) {
    cosSin(shaftAngle, cosine, sine);
    buzz_.addTo(out, cosine, sine);
  }
  for (std::size_t n = 0; n < kBlock; ++n) angle[n] = spec_.blades * shaftAngle[n];
  cosSin(angle, cosine, sine);
  passing_.addTo(out, cosine, sine);
}

}  // namespace aero
