// The physics, against closed-form answers and published correlations.
#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numeric>
#include <set>
#include <sstream>

#include "atmosphere.hpp"
#include "catalog.hpp"
#include "check.hpp"
#include "coach.hpp"
#include "cockpit.hpp"
#include "core_start.hpp"
#include "duct.hpp"
#include "fan_noise.hpp"
#include "jet_noise.hpp"
#include "propeller.hpp"
#include "scenario.hpp"
#include "spectrum.hpp"
#include "turbine.hpp"

using namespace aero;

namespace {

double toDb(double meanSquare) { return 10.0 * std::log10(meanSquare / 4e-10); }

void testMathematics() {
  checkNear(besselJ(0, 1.0), 0.7651976865579666, 1e-13, "J0(1)");
  checkNear(besselJ(4, 5.0), 0.39123236045864818, 1e-13, "J4(5)");
  checkNear(besselJ(-3, 2.0), -0.12894324947440208, 1e-13, "J-3(2)");
  checkNear(besselJ(60, 48.0), 0.000245751851523, 1e-14, "J60(48)");
  checkNear(besselJ(5, 0.0), 0.0, 0.0, "J5(0)");
  // Five arguments side by side, against Bessel's integral. Over a full turn the plain
  // sum gives that exactly, once it has more points than order and argument together.
  const std::array<double, 5> arguments = {0.0, 0.3, 7.0, 90.0, 410.0};
  std::vector<std::array<double, 5>> rows(260);
  besselRows<5>(0, arguments, rows);
  for (std::size_t k = 0; k < arguments.size(); ++k) {
    constexpr int kPoints = 1024;
    double worst = 0.0, alone = 0.0;
    for (int n = 0; n < 260; ++n) {
      double sum = 0.0;
      for (int i = 0; i < kPoints; ++i) sum += std::cos(n * (kTwoPi * i / kPoints) - arguments[k] * std::sin(kTwoPi * i / kPoints)) / kPoints;
      const double one = rows[static_cast<std::size_t>(n)][k];
      worst = std::max(worst, std::abs(one - sum)), alone = std::max(alone, std::abs(one - besselJ(n, arguments[k])));
    }
    check(worst < 1e-12, "a row of Bessel functions agrees with Bessel's integral at x = " + std::to_string(arguments[k]));
    check(alone < 1e-12, "a row of Bessel functions agrees with one at a time at x = " + std::to_string(arguments[k]));
  }

  // The block at a time against the library: sines, and a sum of 96 gliding overtones.
  Rng dice(4);
  Block angle, cosine, sine, sum{}, stepped, unused;
  for (double& v : angle) v = dice.range(-600.0, 600.0);
  cosSin(angle, cosine, sine), cosSin(2.0, 0.7, unused, stepped);
  double worst = 0.0;
  for (int n = 0; n < kBlock; ++n) worst = std::max({worst, std::abs(cosine[n] - std::cos(angle[n])), std::abs(sine[n] - std::sin(angle[n])), std::abs(stepped[n] - std::sin(2.0 + 0.7 * n))});
  check(worst < 2e-13, "sines of a whole block agree with the library's");
  Overtones overtones(96);
  std::vector<std::array<double, 4>> from(96);
  for (int i = 0; i < 96; ++i) {
    auto& [c1, s1, c2, s2] = from[i] = {dice.gauss(), dice.gauss(), dice.gauss(), dice.gauss()};
    overtones.to(i + 1, c1, s1), overtones.to(i + 1, c2, s2);
  }
  overtones.addTo(sum, cosine, sine);
  worst = 0.0;
  for (int n = 0; n < kBlock; ++n) {
    double plain = 0.0;
    for (int i = 0; i < 96; ++i) {
      const auto& [c1, s1, c2, s2] = from[i];
      const double f = (n + 1.0) / kBlock;
      plain += lerp(c1, c2, f) * std::cos((i + 1) * angle[n]) + lerp(s1, s2, f) * std::sin((i + 1) * angle[n]);
    }
    worst = std::max(worst, std::abs(sum[n] - plain));
  }
  check(worst < 1e-9, "overtones summed for a whole block agree with a plain sum");

  std::vector<double> tone(65536);
  for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = std::sqrt(2.0) * std::sin(kTwoPi * 1234.5 * static_cast<double>(i) * kDt);
  const Spectrum s = analyze(tone, 16384);
  checkNear(s.totalPower(), 1.0, 0.01, "spectrum keeps the power of a sine");
  checkNear(s.peakHz(100, 5000), 1234.5, 0.2, "peak frequency");
  checkNear(measure(tone).kurtosis, 1.5, 0.01, "kurtosis of a sine");

  Rng a(7), b(7), c(8);
  bool same = true, differs = false;
  for (int i = 0; i < 1000; ++i) {
    const double x = a.uniform();
    same = same && x == b.uniform();
    differs = differs || x != c.uniform();
  }
  check(same && differs, "random numbers follow the seed");

  Rng r(3);
  SimilarityNoise noise(SimilarityNoise::Shape::LargeScale);
  noise.setPeak(250.0);
  std::vector<double> x(48000 * 8);
  for (double& v : x) v = noise.tick(r);
  checkNear(std::sqrt(analyze(x).totalPower()), 1.0, 0.08, "similarity noise has unit level");

  // The slow random wander behind every breathing tone and gust.
  for (const double hz : {2.0, 20.0}) {
    Drift drift(hz, r);
    double total = 0.0, squares = 0.0, slope = 0.0, last = drift.value();
    constexpr int kSteps = 2'000'000;
    for (int i = 0; i < kSteps; ++i) {
      const double v = drift.step(r);
      total += v, squares += v * v, slope += square(v - last), last = v;
    }
    const std::string name = "drift at " + std::to_string(hz) + " Hz";
    checkNear(total / kSteps, 0.0, 0.05, name + ": mean");
    checkNear(squares / kSteps, 1.0, 0.08, name + ": variance");
    checkNear(std::sqrt(slope / squares) / (kBlock * kDt) / kTwoPi, hz, 0.25 * hz, name + ": bandwidth");
  }
}

void testAtmosphere() {
  // ISO 9613-1, 10 C and 70 %, dB per km at the octave centres from 63 Hz.
  const std::array<double, 8> octave = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
  const std::array<double, 8> table = {0.12, 0.41, 1.04, 1.93, 3.66, 9.66, 32.8, 117};
  for (std::size_t i = 0; i < octave.size(); ++i)
    checkNear(1000.0 * airAbsorptionDbPerMetre(octave[i], 10.0, 70.0), table[i], 0.03 * table[i] + 0.01, "air absorption at " + std::to_string(octave[i]) + " Hz");

  // The filter has to deliver what the formula promises.
  AirFilter filter;
  filter.setDistance(500.0);
  for (double hz : {500.0, 2000.0, 4000.0}) {
    double in = 0.0, out = 0.0;
    for (int i = 0; i < 9600; i += kBlock) {
      Block v;
      for (int k = 0; k < kBlock; ++k) v[k] = std::sin(kTwoPi * hz * (i + k) * kDt);
      const Block w = filter.process(v);
      for (int k = 0; k < kBlock; ++k)
        if (i + k > 960) in += v[k] * v[k], out += w[k] * w[k];
    }
    checkNear(10.0 * std::log10(in / out), 500.0 * airAbsorptionDbPerMetre(hz), 0.8, "air filter over 500 m at " + std::to_string(hz) + " Hz");
  }
}

void testJets() {
  // Similarity spectra where their published pieces join.
  checkNear(tamLargeScaleDb(1.0), 0.0, 0.02, "large-scale spectrum peaks at 0 dB");
  checkNear(tamLargeScaleDb(2.5), -5.4, 0.15, "large-scale spectrum at 2.5 f0");
  checkNear(tamLargeScaleDb(0.5), -3.0, 0.15, "large-scale spectrum at 0.5 f0");
  checkNear(tamFineScaleDb(1.0), 0.0, 0.02, "fine-scale spectrum peaks at 0 dB");
  checkNear(tamFineScaleDb(10.0), -11.8, 0.15, "fine-scale spectrum at 10 f0");
  checkNear(tamFineScaleDb(0.05), -9.5, 0.15, "fine-scale spectrum at 0.05 f0");

  // Stone's correlation: a slow warm jet and a fast hot one, 100 m away.
  const JetStream slow{1.4, 300.0, 288.15 / 0.8}, fast{0.9, 900.0, 288.15 / 0.17};
  const auto at100 = [](const JetStream& j, double angle) { return jetMixingDb(j, j.velocity, 0.0, angle) - 40.0; };
  checkNear(at100(slow, 90), 98.1, 1.0, "300 m/s jet at 90 degrees");
  checkNear(at100(slow, 150), 106.3, 1.5, "300 m/s jet at 150 degrees");
  checkNear(at100(fast, 60), 105.2, 1.0, "900 m/s jet at 60 degrees");
  checkNear(at100(fast, 120), 126.0, 1.0, "900 m/s jet at 120 degrees");
  // Lighthill: sound power climbs with about the eighth power of velocity.
  JetStream cold{1.0, 200.0, 288.15};
  checkNear(jetMixingDb(cold, 250, 0, 90) - jetMixingDb(cold, 125, 0, 90), 24.0, 3.5, "eighth-power law");
  check(jetMixingDb(cold, 250, 100, 90) < jetMixingDb(cold, 250, 0, 90) - 2.0, "flight speed quietens a jet");
  // Beyond the range of the correlation, more jet still has to mean more noise.
  for (double angle = 60.0; angle <= 170.0; angle += 10.0)
    for (double v = 500.0; v < 1000.0; v += 50.0) {
      const JetStream hot{0.8, v, 1500.0};
      check(jetMixingDb(hot, v + 50.0, 0, angle) > jetMixingDb(hot, v, 0, angle) - 0.4, "a faster jet is no quieter at " + std::to_string(angle) + " degrees, " + std::to_string(v) + " m/s");
    }

  // What comes out of the generator is what the correlation says.
  for (const double angle : {50.0, 90.0, 145.0}) {
    Rng rng(4);
    const JetStream stream{0.9, 450.0, 700.0};
    JetNoise jet(stream, 0.0, rng);
    double sum = 0.0;
    constexpr int kBlocks = 7500;
    for (int i = 0; i < kBlocks; ++i) {
      jet.update({.stream = stream, .angle = angle}, rng);
      for (int k = 0; k < kBlock; ++k) sum += square(jet.tick(rng));
    }
    checkNear(toDb(sum / (kBlocks * kBlock)), jetMixingDb(stream, 450.0, 0.0, angle), 0.8, "rendered jet noise at " + std::to_string(angle) + " degrees");
  }

  // An engine's jet stem is the sum of all its streams, the core sheltered by
  // the bypass.
  for (const double angle : {90.0, 140.0}) {
    TurbineSpec spec;
    spec.line = {{0.0, 0.2, 0.6, 0.03}, {1.0, 1.0, 1.0, 1.0}};
    spec.jets = {{1.2, 420.0, 800.0}, {2.6, 290.0, 330.0}};
    auto engine = makeTurbineEngine(spec, 4);
    engine->settle(1.0);
    Aspect aspect;
    aspect.toListener = {std::cos(angle * kPi / 180.0), std::sin(angle * kPi / 180.0), 0.0};
    std::array<StemFrame, kBlock> block;
    double sum = 0.0;
    constexpr int kBlocks = 7500;
    for (int i = -200; i < kBlocks; ++i) {
      engine->process(block, aspect);
      if (i >= 0)
        for (const StemFrame& f : block) sum += square(f[Stem::Jet]);
    }
    const double want = std::pow(10.0, 0.1 * jetMixingDb(spec.jets[0], 420.0, 0.6 * 290.0, angle)) + std::pow(10.0, 0.1 * jetMixingDb(spec.jets[1], 290.0, 0.0, angle));
    checkNear(toDb(sum / (kBlocks * kBlock)), 10.0 * std::log10(want), 1.0, "core and bypass jet together at " + std::to_string(angle) + " degrees");
  }

  // A jet that brushes a wing is louder below it, more so ahead than straight down,
  // and no louder for somebody who stands level with it.
  const auto gain = [](Vec3 toListener) {
    double power[2] = {};
    for (const bool wing : {false, true}) {
      TurbineSpec spec;
      spec.line = {{0.0, 0.2, 0.6, 0.03}, {1.0, 1.0, 1.0, 1.0}};
      spec.jets = {{1.2, 420.0, 800.0}, {2.6, 290.0, 330.0}};
      spec.underWing = wing;
      auto engine = makeTurbineEngine(spec, 4);
      engine->settle(1.0);
      std::array<StemFrame, kBlock> block;
      for (int i = -200; i < 7500; ++i) {
        engine->process(block, {.toListener = toListener});
        if (i >= 0)
          for (const StemFrame& f : block) power[wing] += square(f[Stem::Jet]);
      }
    }
    return 10.0 * std::log10(power[1] / power[0]);
  };
  checkNear(gain({0.0, 1.0, 0.0}), 0.0, 0.05, "level with the wing, its edge is silent");
  checkNear(gain({0.0, 0.0, -1.0}), 3.0, 1.0, "straight below, the wing adds as much as the jet");
  check(gain({0.7, 0.0, -0.7}) > gain({0.0, 0.0, -1.0}) + 1.0, "ahead it adds more");

  // Shock formation: symmetric in, steep-fronted out, never louder, no offset.
  // Undisturbed, the cascade is nothing but a delay.
  ShockFormer still, strong;
  strong.set(4.0e-3, 2100.0), still.set(0.0, 2100.0);
  constexpr int kDelay = ShockFormer::kStages;
  double before = 0, after = 0, mean = 0, rise = 0, fall = 0, last = 0, drift = 0;
  const auto wave = [](int i) { return 3000.0 * std::sin(kTwoPi * 1000.0 * i * kDt); };
  Block leaning, unhurried;
  for (int i = 0; i < 48000; ++i) {
    const int k = i % kBlock;
    if (k == 0) {
      for (int j = 0; j < kBlock; ++j) leaning[j] = unhurried[j] = wave(i + j);
      strong.process(leaning, 1.0), still.process(unhurried, 1.0);
    }
    const double x = wave(i), y = leaning[k], z = unhurried[k];
    if (i > 4800) {
      before += x * x, after += y * y, mean += y;
      rise = std::max(rise, y - last), fall = std::max(fall, last - y);
      drift = std::max(drift, std::abs(z - wave(i - kDelay)));
    }
    last = y;
  }
  check(drift < 1e-3, "a quiet wave keeps its shape");
  check(after < before * 1.001 && after > 0.05 * before, "shocks lose energy, not all of it");
  check(std::abs(mean / 43200) < 30.0, "shocks leave no offset");
  check(rise > 2.5 * fall, "compressions steepen into shocks: rise " + std::to_string(rise) + ", fall " + std::to_string(fall));
  check(steepeningPerPascal(1.0, 100.0) > steepeningPerPascal(1.0, 10.0), "steepening grows with distance");
}

void testFanAndCore() {
  // Tyler & Sofrin: enough vanes keep blade passing inside the duct.
  check(!fanToneCutOn(36, 80, 1, 0.9), "36 blades and 80 vanes are cut off");
  check(fanToneCutOn(36, 40, 1, 0.9), "36 blades and 40 vanes are cut on");
  check(fanToneCutOn(22, 50, 2, 0.6) || fanToneCutOn(22, 50, 3, 0.6), "harmonics escape sooner");
  check(fanToneCutOn(24, 0, 1, 0.3), "without vane data nothing is assumed");

  const FanSpec fan;
  const FanLevels slow = fanLevels(fan, 0.3, 0.45, 1.5), fast = fanLevels(fan, 1.0, 1.5, 1.5);
  check(slow.buzz == 0.0 && fast.buzz > fast.inletBroadband - 25.0, "buzz-saw needs supersonic tips");
  check(fast.inletBroadband > slow.inletBroadband + 10.0, "fan noise grows with speed");
  check(inletBeam(30) > 5 * inletBeam(120) && aftBeam(120) > 5 * aftBeam(30), "fan beams point the right way");
  check(buzzBeam(120) > 0.2 * buzzBeam(55) && buzzBeam(150) < 0.06 * buzzBeam(55), "the buzz is heard abeam, and not from behind");

  // No two engines saw alike, be it the next serial number or another type.
  const auto pitch = [](const FanSpec& f) { return 1.2 * kSoundSpeed / (kPi * f.diameter); };
  const auto sawing = [&](const FanSpec& f, std::uint64_t seed, double turns = 0.0, double angle = 55.0) {
    Rng rng(seed);
    const double hz = turns > 0.0 ? turns : pitch(f);
    FanNoise noise(f, hz, rng);
    std::vector<double> x(96000);
    Block turned, tones;
    for (std::size_t i = 0; i < x.size(); ++i) {
      if (i % kBlock == 0) {
        noise.update(hz, angle, 0.0, rng);
        for (std::size_t k = 0; k < kBlock; ++k) turned[k] = kTwoPi * std::fmod(hz * kDt * static_cast<double>(i + k), 1.0);
        noise.addTones(tones = {}, turned);
      }
      x[i] = tones[i % kBlock] + noise.tick(rng);
    }
    return analyze(x, 32768);
  };
  const auto apart = [&](const FanSpec& f, const FanSpec& g, std::uint64_t further) {
    double sum = 0.0;
    for (std::uint64_t seed = 1; seed < 5; ++seed) {
      const Spectrum a = sawing(f, seed), b = sawing(g, seed + further);
      std::vector<double> d;
      for (int order = 4; order < 16; ++order)
        d.push_back(toDb(a.bandPower(order * pitch(f) - 4.0, order * pitch(f) + 4.0)) - toDb(b.bandPower(order * pitch(g) - 4.0, order * pitch(g) + 4.0)));
      sum += 0.25 * measure(d).rms;
    }
    return sum;
  };
  const FanSpec wide{.blades = 22, .diameter = 3.25}, narrow{.blades = 22, .diameter = 1.88};
  check(apart(wide, wide, 1) > 5.0, "every engine saws to a pattern of its own");
  check(apart(wide, narrow, 0) > 5.0, "and so does every type");
  // A rasp, not a chord: the weight lies near half the blade-passing pitch, and
  // the high orders spread into skirts while the low ones stay lines.
  double low = 0.0, high = 0.0, bass = 0.0, treble = 0.0, second = 0.0;
  for (std::uint64_t seed = 1; seed < 5; ++seed) {
    const Spectrum s = sawing(narrow, seed);
    const double hz = pitch(narrow);
    const auto line = [&](int order, double half) { return s.bandPower(order * hz - half, order * hz + half); };
    for (int order = 2; order < 22; ++order) (order < 11 ? low : high) += line(order, 9.0);
    for (int order = 5; order < 10; ++order) bass += 0.05 * line(order, 2.0) / line(order, 9.0);
    for (int order = 30; order < 35; ++order) treble += 0.05 * line(order, 2.0) / line(order, 9.0);
    second += line(44, 9.0);
  }
  check(high > 1.3 * low && bass > 0.8 && treble < 0.65, "the buzz is a rasp, not a chord");
  check(toDb(second) < toDb(low + high) - 25.0, "ahead of supersonic blades no second harmonic stands out: " + std::to_string(toDb(second) - toDb(low + high)) + " dB");

  // Heidmann's bell for the noise of the blades: read between the tones, in 1/3 octaves.
  const FanSpec plain{.blades = 22, .diameter = 2.0};
  std::array<double, 5> density{};
  constexpr double kBpf = 22 * 25.0;
  for (std::uint64_t seed = 1; seed < 5; ++seed) {
    const Spectrum s = sawing(plain, seed, 25.0);
    for (int k = 0; k < 5; ++k) density[static_cast<std::size_t>(k)] += s.bandPower((k + 0.3) * kBpf, (k + 0.7) * kBpf);
  }
  for (const int k : {0, 1, 3, 4}) {
    const auto bell = [](double ratio) { return -0.5 * 10.0 * std::log10(std::exp(1.0)) * square(std::log(ratio / 2.5) / std::log(2.2)); };
    const double ratio = k + 0.5, got = toDb(density[static_cast<std::size_t>(k)] * ratio) - toDb(density[2] * 2.5);
    checkNear(got, bell(ratio), 1.5, "fan noise follows Heidmann's bell at " + std::to_string(ratio) + " times blade passing");
  }

  // Behind the fan the edge of its stream blurs the tones, the octave (6 dB down where
  // it is made) more than the first. What the lines lose is found beside them.
  const FanSpec tight{.blades = 60, .diameter = 6.0, .spacing = 20, .lining = 0};
  double first = 0.0, octave = 0.0, all = 0.0;
  for (std::uint64_t seed = 1; seed < 5; ++seed) {
    const Spectrum s = sawing(tight, seed, 15.0, 130.0);
    const auto line = [&](double hz) { return s.bandPower(hz - 30.0, hz + 30.0) - s.bandPower(hz - 60.0, hz - 30.0) - s.bandPower(hz + 30.0, hz + 60.0); };
    first += line(900.0) / 4, octave += line(1800.0) / 4, all += s.bandPower(20.0, 23000.0) / 4;
  }
  // Four harmonics carry 1.44 times the power of the first.
  const double mach = FanNoise::relativeTipMach(tight, 15.0, 1.0, 0.0);
  const FanLevels made = fanLevels(tight, 1.0, mach, mach);
  check(toDb(octave) < toDb(first) - 12.0, "the edge of a stream blurs the treble: octave " + std::to_string(toDb(octave) - toDb(first)) + " dB");
  checkNear(toDb(all), toDb(square(splToPa(made.aftBroadband)) + 1.44 * square(splToPa(made.aftTone))), 1.0, "tones and noise of a fan, all told");

  const CoreCycle big{45, 780, 1650, 2.8e6 / 101325, 850, true};
  checkNear(corePowerLevelDb(big), 137.6, 0.3, "combustor power of a big turbofan");
}

// The same blade in the time domain: rotating point forces and point volumes,
// summed over emission time. No Bessel functions, no convection factors: they
// have to come out by themselves. Returns the RMS of blade harmonic m at 1 m
// from where the propeller was when it made the sound.
double rotatingSources(const PropellerSpec& spec, const PropellerState& s, int m, bool loading) {
  const std::array<double, 9> edges = {0.25, 0.35, 0.45, 0.55, 0.65, 0.75, 0.85, 0.94, 1.0};
  const double radius = 0.5 * spec.diameter, sinAxis = std::sqrt(1.0 - s.cosAxis * s.cosAxis);
  const double heardPeriod = kTwoPi / s.omega * (1.0 - s.airspeed / kSoundSpeed * s.cosAxis);
  const double heardOmega = kTwoPi / heardPeriod * m * spec.blades;
  double shares = 0.0;
  for (std::size_t i = 0; i < 8; ++i) {
    const double z = 0.5 * (edges[i] + edges[i + 1]);
    shares += z * z * std::sqrt(1.0 - z) * (edges[i + 1] - edges[i]);
  }
  std::complex<double> sum = 0.0;
  constexpr int kSteps = 4096;
  for (std::size_t i = 0; i < 8; ++i) {
    const double z = 0.5 * (edges[i] + edges[i + 1]), width = edges[i + 1] - edges[i], r = z * radius;
    const double share = z * z * std::sqrt(1.0 - z) * width / shares;
    const double chord = spec.chord * (z < 0.75 ? 1.0 : 1.0 - 1.4 * (z - 0.75));
    const double volume = 0.68 * chord * chord * spec.thickness * (1.0 + 2.0 * std::max(0.0, 0.75 - z)) * width * radius;
    for (int k = 0; k < kSteps; ++k) {
      const double tau = kTwoPi / s.omega * k / kSteps, turn = kTwoPi * k / kSteps;
      const double heard = tau - (s.airspeed * tau * s.cosAxis + r * sinAxis * std::cos(turn)) / kSoundSpeed;
      const double dTau = kTwoPi / s.omega / kSteps;
      // Air is pushed backwards by the thrust and along with the blade by the torque.
      const double force = -s.thrust * share * s.cosAxis - s.torque * share / r * std::sin(turn) * sinAxis;
      const double source = loading ? force / kSoundSpeed : kAirDensity * volume * spec.blades * heardOmega;
      sum += source * std::polar(dTau, -heardOmega * heard);
    }
  }
  return 2.0 / heardPeriod * heardOmega / (4.0 * kPi) * std::abs(sum) / std::numbers::sqrt2;
}

void testPropellers() {
  // One propeller, seen from the side, against textbook levels.
  const auto levels = [](const PropellerSpec& spec, const PropellerState& state, double metres, int harmonics) {
    Propeller p(spec, 3);
    for (int i = 0; i < 300; ++i) p.update(state);
    std::vector<double> x(1 << 17);
    Block angle{};
    for (std::size_t i = 0; i < x.size(); i += kBlock) {
      p.update(state);
      for (std::size_t k = 0; k < kBlock; ++k) angle[k] = std::fmod((k > 0 ? angle[k - 1] : angle.back()) + state.omega * kDt, kTwoPi);
      const Block sound = p.render(angle);
      std::copy(sound.begin(), sound.end(), &x[i]);
    }
    const Spectrum s = analyze(x, 32768);
    const double bladeRate = state.omega / kTwoPi * spec.blades;
    std::vector<double> out;
    for (int m = 1; m <= harmonics; ++m) out.push_back(toDb(s.bandPower(m * bladeRate - 6, m * bladeRate + 6)) - 20.0 * std::log10(metres));
    return out;
  };
  // Gutin (1936): 3 blades, 3 m, 2000 rpm, 1 MW and 10 kN at 110 degrees, 100 m.
  const double turn = kTwoPi * 2000.0 / 60.0;
  const PropellerSpec gutin{.blades = 3, .diameter = 3.0, .chord = 0.05, .thickness = 0.0001, .mismatch = 0.0, .inflowDistortion = 0.0, .broadband = 0.0};
  checkNear(levels(gutin, {.omega = turn, .thrust = 1e4, .torque = 1e6 / turn, .cosAxis = std::cos(110 * kPi / 180)}, 100.0, 1)[0], 102.2, 2.5, "Gutin's loading noise");

  // Loading alone and thickness alone, parked and flying.
  const PropellerSpec thin{.blades = 3, .diameter = 2.0, .chord = 0.01, .thickness = 1e-6, .mismatch = 0.0, .inflowDistortion = 0.0, .broadband = 0.0};
  PropellerSpec thick = thin;
  thick.thickness = 1.0;
  for (const double airspeed : {0.0, 120.0})
    for (const double degrees : {50.0, 85.0, 120.0}) {
      PropellerState pull{.omega = 260.0, .thrust = 4000.0, .torque = 1000.0, .cosAxis = std::cos(degrees * kPi / 180), .airspeed = airspeed};
      PropellerState idle{.omega = 260.0, .cosAxis = pull.cosAxis, .airspeed = airspeed};
      const auto loading = levels(thin, pull, 1.0, 3), volume = levels(thick, idle, 1.0, 3);
      for (int m : {1, 3}) {
        const std::string where = " noise, harmonic " + std::to_string(m) + " at " + std::to_string(static_cast<int>(degrees)) + " degrees, " + std::to_string(static_cast<int>(airspeed)) + " m/s";
        checkNear(loading[static_cast<std::size_t>(m - 1)], toDb(square(rotatingSources(thin, pull, m, true))), 0.3, "loading" + where);
        checkNear(volume[static_cast<std::size_t>(m - 1)], toDb(square(rotatingSources(thick, idle, m, false))), 0.3, "thickness" + where);
      }
    }
}

// An "aircraft" that emits a pure tone, to measure the air and the ears alone.
class ToneEngine : public Engine {
 public:
  explicit ToneEngine(double hz, Stem stem = Stem::Jet) : hz_(hz), stem_(stem) {}
  void start() override {}
  void stop() override {}
  void settle(double, double) override {}
  void process(std::span<StemFrame> out, const Aspect&) override {
    for (StemFrame& f : out) {
      f = StemFrame{};
      f[stem_] = std::sin(phase_);
      phase_ += kTwoPi * hz_ * kDt;
    }
  }
  void setStarter(bool) override {}
  void setFuel(bool) override {}
  Telemetry telemetry() const override { return {}; }

 private:
  double hz_, phase_ = 0.0;
  Stem stem_;
};

class HissEngine final : public ToneEngine {
 public:
  explicit HissEngine(std::uint64_t seed) : ToneEngine(0.0), rng_(seed) {}
  void process(std::span<StemFrame> out, const Aspect&) override {
    for (StemFrame& f : out) f = StemFrame{}, f[Stem::Jet] = rng_.gauss();
  }

 private:
  Rng rng_{5};
};

// Remembers what it was told.
class ObedientEngine final : public ToneEngine {
 public:
  explicit ObedientEngine(int serial) : ToneEngine(100.0) { state_.gauges[0].value = serial; }
  void start() override { state_.phase = Phase::Running; }
  void stop() override { state_.phase = Phase::Off; }
  void setStarter(bool on) override { state_.starter = on; }
  void setFuel(bool on) override { state_.fuel = on; }
  Telemetry telemetry() const override {
    Telemetry t = state_;
    t.gauges[1].value = throttle_;
    return t;
  }

 private:
  Telemetry state_;
};

void testControls() {
  Aircraft twin;
  twin.id = "twin", twin.startSeconds = 2.0;
  twin.mounts = {{0, 5, 0}, {0, -5, 0}};
  int built = 0;
  twin.makeEngine = [&built](std::uint64_t) { return std::make_unique<ObedientEngine>(++built); };
  const auto run = [](Scene& s, double seconds) {
    std::vector<StereoFrame> f(static_cast<std::size_t>(seconds * kSampleRate));
    s.render(f);
  };
  Scene scene(twin, {});
  scene.setStarter(1, true);
  check(scene.engineCount() == 2 && scene.telemetry(1).starter && !scene.telemetry(0).starter, "each engine has its own starter");
  scene.setFuel(0, true);
  check(scene.telemetry(0).fuel && !scene.telemetry(1).fuel, "and its own fuel");

  scene.start();
  check(scene.telemetry(1).automatic, "an engine waiting for its turn belongs to the crew");
  run(scene, 0.5);
  check(scene.telemetry(0).phase == Phase::Running && scene.telemetry(1).phase == Phase::Off, "the crew starts one after another");

  // Walking to another spot takes the engines along as they are.
  scene.setThrottle(0.4);
  SceneOptions inside;
  inside.view = View::Cockpit;
  Scene cockpit(twin, inside);
  cockpit.adopt(scene);
  check(cockpit.telemetry(0).gauges[0].value == 1 && cockpit.telemetry(1).gauges[0].value == 2, "a change of view keeps the engines");
  checkNear(cockpit.telemetry(0).gauges[1].value, 0.4, 0.02, "and their levers");
  run(cockpit, 0.3);
  check(cockpit.telemetry(1).phase == Phase::Off, "a pending start is not brought forward");
  run(cockpit, 0.3);
  check(cockpit.telemetry(1).phase == Phase::Running, "nor forgotten");

  // Back outside, the sound does not set out only now.
  Aircraft whistle;
  whistle.id = "whistle";
  whistle.mounts = {{0, 0, 0}};
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(1000.0); };
  Scene within(whistle, inside), outside(whistle, {});
  outside.adopt(within);
  std::vector<StereoFrame> first(480);
  outside.render(first);
  check(std::any_of(first.begin(), first.end(), [](const StereoFrame& f) { return std::abs(f.left) > 0.01; }), "a change of view does not wait for the sound to travel");

  Scene byHand(twin, {});
  byHand.start();
  byHand.setStarter(1, true);
  run(byHand, 2.0);
  check(byHand.telemetry(0).phase == Phase::Running && byHand.telemetry(1).phase == Phase::Off, "taking the controls calls the crew off");
  byHand.start();
  run(byHand, 0.1);
  check(byHand.telemetry(1).phase == Phase::Running, "the crew does not wait for engines that already run");
}

// The start of a gas turbine without the engine around it.
void testCoreStart() {
  const StartSpec spec;
  struct Result {
    double hottest = 0.0, speed = 0.0;
    bool lit = false, hung = false;
  };
  const auto attempt = [&](double fuelAt, double starterUntil = 1.0) {
    CoreStart core(spec, 0.6, 9.0);
    Result r;
    bool fuel = false, starter = true;
    for (double t = 0.0; t < 90.0; t += 0.002) {
      fuel = fuel || core.speed() >= fuelAt;
      starter = starter && core.speed() < std::min(starterUntil, spec.cutout);
      core.step(0.002, starter, fuel);
      r.hottest = std::max(r.hottest, core.temperature()), r.speed = std::max(r.speed, core.speed());
      r.lit = r.lit || core.lit(), r.hung = r.hung || core.hung();
    }
    return r;
  };
  const Result good = attempt(spec.fuelOn);
  check(good.lit && good.speed > 0.59 && !good.hung, "fuel at the right speed starts it");
  checkNear(good.hottest, spec.peak, 40.0, "at the right temperature");
  const Result motored = attempt(2.0);
  check(!motored.lit && motored.hottest < 40.0, "without fuel nothing burns");
  checkNear(motored.speed, spec.motoring, 0.01, "and the starter alone gets it to its motoring speed");
  double last = 1e9;
  for (const double part : {0.0, 0.2, 0.4, 0.6, 0.8, 1.0}) {
    const double hottest = attempt(part * spec.fuelOn).hottest;
    check(hottest < last + 1.0, "the longer the fuel waits, the cooler the start");
    last = hottest;
  }
  const Result early = attempt(0.0);
  check(early.hottest > spec.limit && early.hung && early.speed < 0.59, "fuel at once: hot and hung");
  const Result dropped = attempt(spec.fuelOn, 1.05 * spec.fuelOn);
  check(dropped.speed < 0.59, "it cannot do without the starter yet");

  // Fuel at once, then no starter: the flame starves on the way down, and as the
  // core cools, its thermometer passes the limit only once.
  StartSpec strict = spec;
  strict.limit = 570;
  CoreStart core(strict, 0.6, 9.0);
  int flames = 0, alarms = 0;
  bool abandoned = false, burnt = false, hot = false;
  for (double t = 0.0; t < 200.0; t += 0.002) {
    abandoned = abandoned || core.speed() > 0.75 * strict.fuelOn;
    core.step(0.002, !abandoned, true);
    flames += core.lit() && !burnt, alarms += core.hot() && !hot;
    burnt = core.lit(), hot = core.hot();
  }
  check(flames == 1 && !burnt && alarms == 1 && !hot, "an abandoned start is over when the flame dies");
}

void testCoach() {
  for (const Aircraft& a : catalog()) {
    const StartGuide& g = a.start;
    // The start note has to stay on a screen of 80 by 24, where all else takes 15 lines and one for every dial.
    const std::string note = g.note + (g.inReality.empty() ? "" : " " + g.inReality) + " ";
    int lines = 1;
    for (std::size_t at = 0, column = 0, end; (end = note.find(' ', at)) != std::string::npos; at = end + 1) {
      if (column + 1 + end - at > 78) ++lines, column = 0;
      column += 1 + end - at;
    }
    check(lines + 15 + a.makeEngine(1)->telemetry().gaugeCount <= 24, a.id + ": the note fits the window");
    check(!a.leftRight || a.mounts.size() == 2, a.id + ": left and right make two");
    check(!g.starter.empty() && !g.fuel.empty() && (g.fuelFirst || !g.waitFor.empty()) && g.note.size() > 40, a.id + " comes with instructions");
    for (int advice = 0; advice <= static_cast<int>(Advice::Idle); ++advice) {
      for (int switches = 0; switches < 16; ++switches) {
        Telemetry t;
        t.phase = Phase::Starting;
        t.advice = static_cast<Advice>(advice);
        t.starter = switches & 1, t.fuel = switches & 2, t.automatic = switches & 4, t.early = switches & 8;
        const Advised says = coach(t, g);
        // Bytes, and every letter used is a single one.
        check(!says.text.empty() && says.text.size() <= 76, a.id + ": the coach's line fits the screen: " + says.text);
        check(says.key == 0 || says.key == 'x' || !t.automatic, "nobody disturbs the crew");
        if (g.cylinders) check(says.text.find("flame") == std::string::npos && says.text.find("It burns") == std::string::npos, a.id + ": a piston engine fires, it does not burn: " + says.text);
        if (says.key != 0) check(says.text.find((says.key == ' ' ? std::string("space") : std::string(1, says.key)) + ": ") != std::string::npos, a.id + ": the key is named: " + says.text);
      }
    }
  }
}

void testSwitchKey() {
  const auto endsOn = [](std::initializer_list<double> events) {
    SwitchKey key;
    bool on = false;
    for (const double at : events) if (key.flips(at)) on = !on;
    return on;
  };
  check(endsOn({1.0}), "a press switches on");
  check(!endsOn({1.0, 1.4}), "a second press switches off");
  check(!endsOn({1.0, 5.0}), "however late");
  check(endsOn({1.0, 1.5, 1.533, 1.566, 1.6, 1.633, 1.666}), "holding the key is one press");
  check(endsOn({1.0, 1.5, 1.5, 1.5, 1.545, 1.545, 1.59}), "also when repeats arrive in bunches");
  check(!endsOn({1.0, 1.5, 1.533, 1.566, 4.0}), "and the next press switches off");
}

void testScene() {
  Aircraft whistle;
  whistle.id = "whistle";
  whistle.mounts = {{0, 0, 0}};
  whistle.flybySpeed = 100.0, whistle.flybyHeight = 100.0, whistle.flybyOffset = 0.0;
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(1000.0); };

  SceneOptions options;
  options.view = View::Flyby;
  options.stillAir = true;
  Scene scene(whistle, options);
  scene.settle(1.0);
  std::vector<StereoFrame> audio(static_cast<std::size_t>(scene.passSeconds() * kSampleRate));
  scene.render(audio);
  const auto heard = [&](double seconds) {
    std::vector<double> x(16384);
    const auto first = static_cast<std::size_t>(seconds * kSampleRate) - x.size() / 2;
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = audio[first + i].left;
    return analyze(x, 8192).peakHz(600, 1700);
  };
  const auto expected = [&](double seconds) {  // solve for the emission time
    const double v = 100.0, h = 100.0 - 1.6, start = -0.5 * scene.passSeconds() * v;
    double emitted = seconds;
    for (int i = 0; i < 200; ++i) emitted = seconds - std::hypot(start + v * emitted, h) / kSoundSpeed;
    const double x = start + v * emitted;
    return 1000.0 / (1.0 + v * x / std::hypot(x, h) / kSoundSpeed);
  };
  checkNear(heard(0.5), expected(0.5), 6.0, "the first pass flies in from afar");
  const double middle = 0.5 * scene.passSeconds();
  for (double t : {middle - 4.0, middle - 2.0, middle + 2.0, middle + 4.0}) checkNear(heard(t), expected(t), 6.0, "Doppler shift at " + std::to_string(t) + " s");
  check(heard(middle - 4.0) > 1350 && heard(middle + 4.0) < 800, "pitch falls as it passes");
  // Seen at 45 degrees coming and going, equally far away, a moving source is
  // 40 log10 of the Doppler ratio apart. The propeller model brings its own.
  for (const auto& [stem, exponent] : {std::pair{Stem::Exhaust, 2.0}, {Stem::Inlet, 2.0}, {Stem::Mechanical, 2.0}, {Stem::Jet, 0.5}, {Stem::Propeller, 0.0}}) {
    whistle.makeEngine = [stem = stem](std::uint64_t) { return std::make_unique<ToneEngine>(10.0, stem); };
    Scene s(whistle, options);
    s.settle(1.0);
    std::vector<StereoFrame> f(static_cast<std::size_t>(s.passSeconds() * kSampleRate));
    s.render(f);
    const double up = 100.0 - 1.6, away = up * std::numbers::sqrt2 / kSoundSpeed, mach = 100.0 / kSoundSpeed;
    const auto level = [&](double emitted) {
      double sum = 0.0;
      const auto first = static_cast<std::size_t>((s.passSeconds() / 2 + emitted + away - 0.25) * kSampleRate);
      for (std::size_t i = first; i < first + 24000; ++i) sum += square(f[i].left) + square(f[i].right);
      return 10.0 * std::log10(sum);
    };
    const double ratio = (1.0 + mach / std::numbers::sqrt2) / (1.0 - mach / std::numbers::sqrt2);
    checkNear(level(-up / 100.0) - level(up / 100.0), 20.0 * exponent * std::log10(ratio), 0.8, std::string("ahead against behind, ") + kStemNames[static_cast<std::size_t>(stem)]);
  }
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(1000.0); };
  const auto leftOverRight = [&](double seconds) {
    double left = 0.0, right = 0.0;
    for (std::size_t i = 0; i < 24000; ++i) {
      const StereoFrame& f = audio[static_cast<std::size_t>(seconds * kSampleRate) + i];
      left += f.left * f.left, right += f.right * f.right;
    }
    return 10.0 * std::log10(left / right);
  };
  check(leftOverRight(middle - 4.0) > 1.5 && leftOverRight(middle + 4.0) < -1.5, "it comes from the left and leaves to the right");

  // The level ride leaves a fly-by more of its swell than a run-up.
  {
    Performance p;
    p.scenario = Scenario::Flyby, p.scene = options;
    const std::vector<StereoFrame> ridden = perform(whistle, p);
    const auto swell = [&](const std::vector<StereoFrame>& f) {
      const auto level = [&](double from) {
        double sum = 0.0;
        for (std::size_t i = 0; i < 96000; ++i) sum += square(f[static_cast<std::size_t>(from * kSampleRate) + i].left);
        return 10.0 * std::log10(sum);
      };
      return level(middle - 1.0) - level(middle - 10.0);
    };
    checkNear(swell(audio) / swell(ridden), Output::kPassRatio, 0.12, "a recorded fly-by swells as it should");
  }

  // Far away, an engine is heard for a while after it has stopped.
  {
    Performance p;
    p.scenario = Scenario::Shutdown, p.scene.distance = 3000.0;
    check(static_cast<double>(perform(whistle, p).size()) * kDt > 3.0 + 3000.0 / kSoundSpeed, "a shutdown ends when its last sound has arrived");
  }

  // Far away, a whistle on the ground loses what ISO 9613-1 says and nothing else.
  for (const double hz : {1000.0, 8000.0}) {
    whistle.makeEngine = [hz](std::uint64_t) { return std::make_unique<ToneEngine>(hz); };
    const auto level = [&](double metres) {
      SceneOptions o;
      o.distance = metres, o.bearing = 90.0, o.stillAir = true;
      Scene s(whistle, o);
      s.settle(1.0);
      std::vector<StereoFrame> f(48000 * 9);
      s.render(f);
      double sum = 0.0;
      for (std::size_t k = 48000; k < f.size(); ++k) sum += f[k].left * f[k].left;
      return 10.0 * std::log10(sum);
    };
    const double extra = level(60.0) - level(300.0) - 20.0 * std::log10(5.0);
    checkNear(extra, 240.0 * airAbsorptionDbPerMetre(hz), 0.9, "air between 60 and 300 m at " + std::to_string(hz) + " Hz");
  }
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(1000.0); };

  // Twice the distance, half the pressure (averaged over the ground dip).
  const auto levelAt = [&](double metres) {
    double sum = 0.0;
    for (int i = 0; i < 6; ++i) {
      SceneOptions o;
      o.distance = metres * (1.0 + 0.03 * i), o.bearing = 90.0, o.stillAir = true;
      Scene s(whistle, o);
      s.settle(1.0);
      std::vector<StereoFrame> f(24000);
      s.render(f);
      for (std::size_t k = 12000; k < f.size(); ++k) sum += f[k].left * f[k].left;
    }
    return 10.0 * std::log10(sum);
  };
  checkNear(levelAt(20) - levelAt(40), 6.0, 1.6, "inverse-distance law");

  // The level a recording is set to: distance counts, travel time does not. A
  // parked aircraft that is already running is heard from the first sample.
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(200.0); };
  const auto reference = [&](double metres) {
    SceneOptions o;
    o.distance = metres, o.bearing = 90.0;
    return 20.0 * std::log10(referenceLevel(whistle, o) + 1e-12);
  };
  for (const double metres : {300.0, 1000.0, 3000.0}) checkNear(reference(50.0) - reference(metres), 20.0 * std::log10(metres / 50.0) + (metres - 50.0) * airAbsorptionDbPerMetre(200.0), 3.0, "reference level at " + std::to_string(metres) + " m");
  {
    SceneOptions o;
    o.distance = 1000.0;
    Scene s(whistle, o);
    s.settle(1.0);
    std::vector<StereoFrame> f(4800);
    s.render(f);
    double first = 0.0, second = 0.0;
    for (std::size_t i = 0; i < 2400; ++i) first += square(f[i].left), second += square(f[i + 2400].left);
    check(first > 0.5 * second, "an engine that is already running is heard at once, however far away");
  }
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(1000.0); };

  // Rendering in odd-sized pieces must not change a sample.
  SceneOptions ramp;
  Scene one(whistle, ramp), two(whistle, ramp);
  std::vector<StereoFrame> whole(5000), pieces(5000);
  one.render(whole);
  for (std::size_t at = 0; at < pieces.size();) {
    const std::size_t n = std::min<std::size_t>(1 + at % 211, pieces.size() - at);
    two.render(std::span(pieces).subspan(at, n));
    at += n;
  }
  bool same = true;
  for (std::size_t i = 0; i < whole.size(); ++i) same = same && whole[i].left == pieces[i].left && whole[i].right == pieces[i].right;
  check(same, "buffer size does not matter");

  // In a cabin an engine far out on one side is heard with both ears: its hum as
  // loud in one as in the other, its whistle not.
  const auto lopsided = [&](double hz) {
    Aircraft wing;
    wing.id = "wing", wing.mounts = {{0, 8, 0}};
    wing.makeEngine = [hz](std::uint64_t) { return std::make_unique<ToneEngine>(hz); };
    SceneOptions o;
    o.view = View::Cockpit;
    Scene s(wing, o);
    std::vector<StereoFrame> f(48000);
    s.render(f);
    double left = 0.0, right = 0.0;
    for (std::size_t i = f.size() / 2; i < f.size(); ++i) left += square(f[i].left), right += square(f[i].right);
    return 10.0 * std::abs(std::log10(left / right));
  };
  double most = 0.0, whistled = 0.0;
  for (double hz = 40.0; hz < 130.0; hz *= 1.1) most = std::max(most, lopsided(hz));
  for (double hz = 2000.0; hz < 6000.0; hz *= 1.1) whistled = std::max(whistled, lopsided(hz));
  check(most < 3.0 && whistled > 3.0, "in the cabin the bass fills both ears: " + std::to_string(most) + " and " + std::to_string(whistled) + " dB apart");

  // Muting must not click: the hum has to fade, not stop, wherever in its swing
  // it is caught.
  whistle.makeEngine = [](std::uint64_t) { return std::make_unique<ToneEngine>(100.0); };
  for (const View view : {View::Ramp, View::Cockpit}) {
    double usual = 0.0, worst = 0.0, rest = 0.0;
    for (std::size_t caught = 0; caught < 8; ++caught) {
      SceneOptions o;
      o.view = view;
      Scene s(whistle, o);
      std::vector<StereoFrame> before(24000 + 64 * caught), after(9600);
      s.render(before);
      s.setStemGain(Stem::Jet, 0.0);
      s.render(after);
      for (std::size_t i = 20000; i < before.size(); ++i) usual = std::max(usual, std::abs(before[i].left - before[i - 1].left));
      for (std::size_t i = 1; i < after.size(); ++i) worst = std::max(worst, std::abs(after[i].left - after[i - 1].left));
      rest = std::max(rest, std::abs(after.back().left));
    }
    check(worst < 1.25 * usual, std::string("muting does not click in the ") + viewName(view) + " view: " + std::to_string(worst / usual));
    check(rest < 1e-3 * usual, std::string("muting mutes in the ") + viewName(view) + " view");
  }

  // A fan metres across blurs its own reflection: no hole where a point has one.
  const auto hiss = [](double size, double metres, int points = 1) {
    Aircraft fan;
    fan.sourceSize = points == 1 ? size : 0.0;
    for (int i = 0; i < points; ++i) fan.mounts.push_back({0, 0, 2.6 + size * ((i + 0.5) / points - 0.5)});
    fan.makeEngine = [](std::uint64_t seed) { return std::make_unique<HissEngine>(seed); };
    SceneOptions o;
    o.distance = metres, o.stillAir = true;
    Scene s(fan, o);
    s.settle(1.0);
    std::vector<StereoFrame> f(48000 * 4);
    s.render(f);
    std::vector<double> x;
    for (const StereoFrame& v : f) x.push_back(v.left);
    return analyze(x, 4096);
  };
  const auto hole = [&](double size) {
    const Spectrum heard = hiss(size, 55.0);
    double least = 1e9;
    for (double hz = 600.0; hz < 1700.0; hz *= 1.05) least = std::min(least, heard.bandPower(hz / 1.12, hz * 1.12) / (0.227 * hz));
    return 10.0 * std::log10(heard.bandPower(100.0, 300.0) / 200.0 / least);
  };
  check(hole(0.0) > 14.0 && hole(3.25) < 11.0, "the ground cuts no deep hole into the sound of a large source");

  // It sounds like a column of small independent sources, from afar and close by.
  for (const auto& [metres, limit] : {std::pair{55.0, 0.8}, std::pair{10.0, 1.5}}) {
    constexpr int kPoints = 9;
    const Spectrum large = hiss(3.25, metres), many = hiss(3.25, metres, kPoints);
    double squares = 0.0;
    for (int third = -10; third <= 7; ++third) {
      const double hz = 1000.0 * std::pow(2.0, third / 3.0);
      squares += square(10.0 * std::log10(large.bandPower(0.891 * hz, 1.122 * hz) / many.bandPower(0.891 * hz, 1.122 * hz) * kPoints)) / 18.0;
    }
    checkNear(std::sqrt(squares), 0.0, limit, "the ground returns the sound of a large source, dB rms by thirds");
  }

  // The loudest jets reach the listener with steep fronts; in the cabin and from
  // slower jets there are none.
  const auto steepness = [](const char* id, View view) {
    SceneOptions o;
    o.view = view;
    Scene s(*findAircraft(id), o);
    s.settle(1.0);
    std::vector<StereoFrame> f(96000);
    s.render(f);
    std::vector<double> slope;
    for (std::size_t i = 1; i < f.size(); ++i) slope.push_back(f[i].left - f[i - 1].left);
    return measure(slope).skewness;
  };
  check(steepness("f16", View::Ramp) > 0.6 && steepness("concorde", View::Ramp) > 1.2, "crackle builds up on the way to the listener");
  check(std::abs(steepness("f16", View::Cockpit)) < 0.15 && std::abs(steepness("b777", View::Ramp)) < 0.15, "and only there");

  // A low hum at ground level is heard twice, once off the tarmac.
  {
    SceneOptions o;
    o.distance = 20.0, o.bearing = 90.0;
    Scene s(whistle, o);
    s.settle(1.0);
    std::vector<StereoFrame> f(48000 * 4);
    s.render(f);
    double left = 0.0, right = 0.0;
    for (std::size_t k = 48000; k < f.size(); ++k) left += square(f[k].left), right += square(f[k].right);
    const double alone = square(1.0 / 20.0) / 2.0 * (48000.0 * 3.0);
    // Dead ahead, the head takes 0.8 dB from either ear.
    checkNear(10.0 * std::log10(0.5 * (left + right) / alone), 20.0 * std::log10(1.85 * 0.91), 0.3, "the ground doubles a low hum");
  }
}

void testWavFiles() {
  const auto folder = std::filesystem::temp_directory_path();
  const std::string path = (folder / ("aerophone-test-" + std::to_string(reinterpret_cast<std::uintptr_t>(&folder)) + ".wav")).string();
  std::vector<StereoFrame> audio(3001);
  for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = {0.9 * std::sin(0.05 * static_cast<double>(i)), -0.4};
  audio[10] = {7.0, 7.0};  // must clip, not wrap
  writeWav(path, audio);
  double rate = 0.0;
  const std::vector<double> back = readWavMono(path, rate);
  checkNear(rate, 48000, 0, "WAV sample rate");
  check(back.size() == audio.size(), "WAV length");
  double worst = 0.0;
  for (std::size_t i = 0; i < back.size() && i < audio.size(); ++i)
    if (i != 10) worst = std::max(worst, std::abs(back[i] - 0.5 * (audio[i].left + audio[i].right)));
  check(worst < 1.0e-4, "WAV samples survive");
  check(back.size() > 10 && back[10] > 0.99, "WAV clipping saturates");

  const auto rejects = [&](const std::string& bytes, const std::string& what) {
    { std::ofstream(path, std::ios::binary) << bytes; }
    bool threw = false;
    try {
      readWavMono(path, rate);
    } catch (const std::exception&) {
      threw = true;
    }
    check(threw, what);
  };
  rejects("", "empty file is rejected");
  rejects("RIFF1234WAVEfmt ", "file cut in its header is rejected");
  rejects(std::string("RIFF\0\0\0\0WAVEdata\xff\xff\xff\xff", 20), "data before format is rejected");
  std::filesystem::remove(path);
}

void testCatalogue() {
  std::set<std::string> ids;
  std::istringstream expected(AEROPHONE_AIRCRAFT);
  std::set<std::string> listed{std::istream_iterator<std::string>(expected), {}};
  for (const Aircraft& a : catalog()) {
    check(ids.insert(a.id).second, a.id + " appears once");
    check(!a.mounts.empty() && a.makeEngine != nullptr && !a.facts.empty() && !a.description.empty(), a.id + " is complete");
    check(findAircraft(a.id) == &a, a.id + " can be found");
  }
  check(ids == listed, "CMakeLists.txt tests exactly the aircraft in the catalogue");
  check(findAircraft("") == nullptr && findAircraft("zeppelin") == nullptr && findAircraft("b7") == nullptr, "vague names find nothing");
  check(findAircraft("spit") != nullptr, "unique prefixes work");

  // The 757 is there for its buzz: most of what is heard ahead of it at full
  // power repeats with every turn of the fan. A 787 hushes along.
  const auto sawing = [](const char* id, double rpm) {
    auto engine = findAircraft(id)->makeEngine(1);
    engine->settle(1.0);
    Aspect aspect;
    aspect.toListener = {0.64, 0.77, 0.0};  // 50 degrees off the nose
    std::array<StemFrame, kBlock> block;
    Loudness ear;
    std::vector<double> x;
    for (int i = 0; i < 1500; ++i) {
      engine->process(block, aspect);
      for (const StemFrame& f : block) x.push_back(ear.process(std::accumulate(f.pa.begin(), f.pa.end(), 0.0)));
    }
    const double turn = kSampleRate * 60.0 / (0.01 * engine->telemetry().gauges[0].value * rpm);
    double best = 0.0;
    for (auto lag = static_cast<std::size_t>(0.99 * turn); lag < static_cast<std::size_t>(1.01 * turn); ++lag)
      best = std::max(best, std::inner_product(x.begin() + static_cast<std::ptrdiff_t>(lag), x.end(), x.begin(), 0.0));
    return best / std::inner_product(x.begin(), x.end(), x.begin(), 0.0);
  };
  check(sawing("b757", 4500) > 0.70 && sawing("b787", 2560) < 0.45, "the 757 buzzes at take-off, the 787 hardly");

  // Switched off, a 727's fan begins to rattle before the last of its song has died:
  // no hole of silence between the two.
  auto fan = findAircraft("b727")->makeEngine(1);
  fan->settle(0.0);
  fan->stop();
  Aspect ahead;
  ahead.toListener = {0.7, 0.7, 0.0};
  std::array<StemFrame, kBlock> block;
  Loudness ear;
  std::vector<double> halves;
  double power = 0.0;
  for (int i = 1; fan->telemetry().phase != Phase::Off && i < 90000; ++i) {
    fan->process(block, ahead);
    for (const StemFrame& f : block) power += square(ear.process(std::accumulate(f.pa.begin(), f.pa.end(), 0.0)));
    if (i % 375 == 0) halves.push_back(toDb(power / (375 * kBlock) + 1e-12)), power = 0.0;
  }
  const auto rattle = halves.end() - 20;  // the last ten seconds
  const double loudest = *std::max_element(rattle, halves.end()), hole = *std::min_element(halves.begin(), rattle);
  check(hole > loudest - 26.0, "no hole before the rattle of a stopping fan: " + std::to_string(hole) + " dB, then " + std::to_string(loudest) + " dB");
}

}  // namespace

int main() {
  testMathematics();
  testAtmosphere();
  testJets();
  testFanAndCore();
  testPropellers();
  testScene();
  testControls();
  testCoreStart();
  testCoach();
  testSwitchKey();
  testWavFiles();
  testCatalogue();
  return report("models");
}
