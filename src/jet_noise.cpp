#include "jet_noise.hpp"

namespace aero {

double tamLargeScaleDb(double r) {
  const double x = std::log10(r);
  if (r >= 2.5) return 5.64174 - 27.7472 * x;
  if (r >= 1.0) return (1.06617 - 45.29940 * x + 21.40972 * x * x) * x;
  if (r >= 0.5) return -38.19338 * x * x - 16.91175 * x * x * x;
  return 2.53895 + 18.4 * x;
}

double tamFineScaleDb(double r) {
  const double x = std::log10(r);
  if (r >= 30.0) return 29.77786 - 38.16739 * x;
  if (r >= 10.0) {
    const double y = std::log10(r / 10.0);
    return -11.8 - (27.2523 + 0.8091863 * y + 14.851964 * y * y) * y;
  }
  if (r >= 1.0) return -(8.1476823 + 3.6523177 * x) * x * x;
  if (r >= 0.15) return (-1.0550362 + 4.9774046 * x) * x * x;
  if (r >= 0.05) {
    const double z = std::log10(20.0 * r / 3.0);
    return -3.5 + (11.874876 + 2.1202444 * z + 7.5211814 * z * z) * z;
  }
  return 9.9 + 14.91126 * x;
}

double jetMixingDb(const JetStream& jet, double velocity, double outside, double angle) {
  if (velocity <= outside + 1.0) return -100.0;
  const double effective = velocity * std::pow(1.0 - outside / velocity, 2.0 / 3.0) / kSoundSpeed;
  const double convection = 0.62 * (velocity - outside) / kSoundSpeed;
  const double area = kPi / 4.0 * square(jet.diameter);
  const double v35 = std::pow(effective, 3.5);
  const double densityExponent = 3.0 * v35 / (0.6 + v35) - 1.0;
  const double theta = std::cos(angle * kPi / 180.0);
  double db = 141.0 + 10.0 * std::log10(area);
  db += 10.0 * std::log10(std::pow(effective, 7.5) / (1.0 + 0.01 * std::pow(effective, 4.5)));
  db += 10.0 * densityExponent * std::log10(293.0 / jet.temperature);
  // Fast eddies radiate along their Mach angle. Behind it the correlation, made
  // for slower jets, would have a jet grow quieter as it speeds up; there the
  // eddies that radiate best, which move more slowly, carry most of the sound.
  const double best = theta < 0.0 ? std::min(convection, -theta / (theta * theta + 0.04)) : convection;
  const double eddy = lerp(best, convection, 0.1);
  db -= 15.0 * std::log10(square(1.0 + eddy * theta) + 0.04 * square(eddy));
  // Cone of silence: the jet bends its own sound away from the axis, a fast hot
  // one more so (slopes estimated from published run-up measurements).
  db -= 0.35 * std::max(0.0, angle - 155.0) + 0.25 * std::max(0.0, angle - 140.0) * smoothstep(0.7, 1.8, velocity / kSoundSpeed);
  return db;
}

// ---------------------------------------------------------- SimilarityNoise

// Pole and zero positions relative to the peak, least-squares fitted to the
// published curves (within 0.3 dB down to 15 dB below the peak).
void SimilarityNoise::setPeak(double hz) {
  const double peak = std::clamp(hz, 3.0, 8000.0);
  if (shape_ == Shape::LargeScale) {
    a_.highpass(2.3863 * peak);
    resonance_.set(1.1183 * peak, 0.6276);
    b_.set(6.4978 * peak, 29.8307 * peak);
    gain_ = dbToGain(11.349) * std::sqrt(kSampleRate / (2.0 * 1.8650 * peak));
  } else {
    a_.highpass(0.2154 * peak);
    b_.set(0.0845 * peak, 0.0505 * peak);
    c_.lowpass(3.2391 * peak);
    d_.lowpass(12.9146 * peak);
    gain_ = dbToGain(5.107) * std::sqrt(kSampleRate / (2.0 * 4.3643 * peak));
  }
}

double SimilarityNoise::tick(Rng& rng) {
  const double x = gain_ * rng.white();
  if (shape_ == Shape::LargeScale) return b_.process(resonance_.lowpass(a_.process(x)));
  return d_.process(c_.process(b_.process(a_.process(x))));
}

// -------------------------------------------------------------- ShockFormer

double steepeningPerPascal(double fromMetres, double toMetres) {
  constexpr double kNonlinearity = 1.2;  // (gamma + 1) / 2
  const double impedance = kAirDensity * kSoundSpeed * kSoundSpeed * kSoundSpeed;
  return kNonlinearity * std::log(toMetres / fromMetres) / impedance * kSampleRate;
}

// ----------------------------------------------------------------- JetNoise

JetNoise::JetNoise(const JetStream& atFullPower, double reheatVelocity, Rng& rng)
    : crackles_(std::max(atFullPower.velocity, reheatVelocity) > 1.6 * kSoundSpeed),
      swell_(1.7, rng) {}

void JetNoise::update(const State& s, Rng& rng) {
  const double velocity = s.stream.velocity;
  const double mach = velocity / kSoundSpeed;
  const double level = splToPa(jetMixingDb(s.stream, velocity, s.outside, s.angle)) * std::exp(0.12 * swell_.step(rng));

  // Peak Strouhal number of the 1/3-octave spectrum falls towards the rear, and
  // is lower for fast hot jets (matched to published F-22A run-up peaks).
  double strouhal;
  if (s.angle < 90.0) strouhal = lerp(1.0, 0.85, s.angle / 90.0);
  else if (s.angle < 110.0) strouhal = lerp(0.85, 0.50, (s.angle - 90.0) / 20.0);
  else if (s.angle < 130.0) strouhal = lerp(0.50, 0.30, (s.angle - 110.0) / 20.0);
  else strouhal = lerp(0.30, 0.20, clamp01((s.angle - 130.0) / 20.0));
  strouhal /= 1.0 + 0.5 * std::max(0.0, mach - 1.0);
  const double band = strouhal * std::max(1.0, velocity - 0.6 * s.outside) / s.stream.diameter;

  // The similarity curves are power spectral densities; their 1/3-octave peaks
  // sit 1.36 and 2.93 times higher than the fitted peak frequency.
  const double rear = smoothstep(105.0, 135.0, s.angle);
  large_.setPeak(band / 1.36);
  fine_.setPeak(band / 2.93);
  largeLevel_.to(level * std::sqrt(rear));
  fineLevel_.to(level * std::sqrt(1.0 - rear));
  rms_ = std::max(level, 1e-6);

  // Shock cells in an over-pressured plume scatter turbulence into a hump that
  // is heard ahead and abeam, rising in pitch as the aircraft goes over.
  const double cell = 1.05 * s.stream.diameter;
  const double eddy = 0.7 * velocity;
  const double doppler = std::max(0.4, 1.0 + eddy / kSoundSpeed * std::cos(s.angle * kPi / 180.0));
  const double abeam = splToPa(jetMixingDb(s.stream, velocity, s.outside, 90.0));
  shockCells_.set(std::clamp(eddy / (cell * doppler), 60.0, 9000.0), 1.8);
  shockLevel_.to(s.shock * smoothstep(1.35, 1.75, mach) * abeam * (1.0 - smoothstep(115.0, 140.0, s.angle)));
}

double JetNoise::tick(Rng& rng) {
  double p = large_.tick(rng) * largeLevel_.tick();
  p += fine_.tick(rng) * fineLevel_.tick();
  if (crackles_) {
    // Real jet turbulence is already lopsided at birth; skewness about 0.4.
    const double u = std::clamp(p / rms_, -5.0, 5.0);
    p = rms_ * (u + 0.066 * (u * u - 1.0));  // the scene steepens it on its way out
  }
  return p + shockCells_.tick(rng) * shockLevel_.tick();
}

}  // namespace aero
