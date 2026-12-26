#include "propeller.hpp"

namespace aero {

namespace {
struct Hit {
  double place, weight;  // radians of rotor turn for two blades, relative strength
};
constexpr std::array<Hit, 3> kHits = {{{1.1, 0.88}, {1.5, 0.38}, {3.0, 0.28}}};
constexpr double kFixed = 0.75;  // share of the unsteady energy that stays in place, at low frequency (estimate)
constexpr double kLife = 0.3;    // eddy life in seconds times the width in hertz of the skirts its lines grow (estimate)
constexpr std::size_t kCrowd = 4;  // large eddies in the disc at any time; twice as many of each smaller size (estimate)
}  // namespace

Propeller::Propeller(const PropellerSpec& spec, std::uint64_t seed) : spec_(spec), rng_(seed), rotorPhaseDrift_(0.15, rng_) {
  for (Drift& d : hitDrift_) d = Drift(6.0, rng_);
  chopped_.set(2500.0, 0.5);
  const int blades = spec_.blades;

  // Fixed manufacturing and tracking errors of this particular propeller.
  std::vector<double> load(static_cast<std::size_t>(blades));
  std::vector<double> angle(static_cast<std::size_t>(blades));
  double mean = 0.0;
  for (int b = 0; b < blades; ++b) {
    load[b] = 1.0 + spec_.mismatch * rng_.gauss();
    angle[b] = kTwoPi * b / blades + 0.1 * spec_.mismatch * rng_.gauss();
    mean += load[b] / blades;
  }

  // A representative blade: chord tapers outboard, sections thin towards the
  // tip, and lift peaks at 80 % radius.
  constexpr std::array<double, 9> edges = {0.25, 0.35, 0.45, 0.55, 0.65, 0.75, 0.85, 0.94, 1.0};
  double loadSum = 0.0;
  for (std::size_t i = 0; i < elements_.size(); ++i) {
    const double z = 0.5 * (edges[i] + edges[i + 1]);
    const double width = edges[i + 1] - edges[i];
    Element& e = elements_[i];
    e.station = z;
    e.chord = spec_.chord * (z < 0.75 ? 1.0 : 1.0 - 1.4 * (z - 0.75));
    const double section = spec_.thickness * (1.0 + 2.0 * std::max(0.0, 0.75 - z));
    e.volume = 0.68 * square(e.chord) * section * width * 0.5 * spec_.diameter;
    e.loadShare = z * z * std::sqrt(1.0 - z) * width;
    loadSum += e.loadShare;
  }
  for (Element& e : elements_) e.loadShare /= loadSum;

  // Enough shaft orders to reach 4 to 5 kHz with the tips near Mach 0.9; for
  // the huge, slow rotor of a helicopter, 2.6 kHz.
  const int orders = std::clamp(static_cast<int>(64.0 * spec_.diameter), 96, 480);
  if (spec_.contraRotating) {
    for (int m = 0; m <= orders / blades; ++m) wakes_.push_back(std::pow(std::max(m, 1), -0.8));
    chops_.resize(wakes_.size());
    bessel_.resize(static_cast<std::size_t>(orders + 8 * blades));
  }
  constexpr double kSmear = 0.7;
  std::array<double, kHits.size()> smear{};
  shaftTones_ = Overtones(static_cast<std::size_t>(4 * blades));
  bladeTones_ = Overtones(static_cast<std::size_t>(orders / blades));
  // Eddies of one size shake the harmonics from a third of their own to three times.
  const auto harmonics = static_cast<std::size_t>(orders / blades);
  gust_.assign(2 * (harmonics + 1), 0.0F);
  double own = 1.0;
  for (std::size_t i = 0; i < swarms_.size(); ++i, own *= 3.0) {
    Swarm& w = swarms_[i];
    w.lowest = i == 0 ? 1 : static_cast<std::size_t>(std::lround(own / 3.0));
    for (std::size_t m = w.lowest; m <= harmonics; ++m) {
      const double away = std::log(static_cast<double>(m) / own) / std::log(3.0);
      if (away >= 1.0 && i + 1 < swarms_.size()) break;
      w.reach.push_back(away > 0.0 && i + 1 == swarms_.size() ? 1.0 : std::cos(0.5 * kPi * away));
    }
    w.eddies.resize(kCrowd << i);
    for (Eddy& e : w.eddies) e.shake.resize(2 * w.reach.size());
  }
  for (int n = 1; n <= orders; ++n) {
    const bool bladeOrder = n % blades == 0;
    if (!bladeOrder && n > 4 * blades) continue;  // mismatch tones die out quickly
    Partial p;
    p.order = n;
    p.bladeOrder = bladeOrder;
    p.fade = smoothstep(1.02, 0.55, static_cast<double>(n) / orders);
    for (int b = 0; b < blades; ++b) {
      p.meanCos += load[b] / mean * std::cos(n * angle[b]) / blades;
      p.meanSin += load[b] / mean * std::sin(n * angle[b]) / blades;
    }
    // A blade meets the wake of cowling and wing, the ground vortex or its own last
    // vortex at fixed places. The harmonics are born where it hits something, start
    // out in step and add up to a thump per blade. In random phase they would drone.
    const double harmonic = static_cast<double>(n) / blades;
    p.together = spec_.whack * smoothstep(1.0, 9.0, harmonic);
    for (std::size_t h = 0; h < kHits.size(); ++h) {
      // Root, middle and tip arrive one after another, which smears the thump
      // over a sixth of a blade passage: a phase that wanders with the order.
      if (bladeOrder) smear[h] += kSmear * rng_.gauss();
      p.hitCos[h] = kHits[h].weight * std::cos(n * kHits[h].place * 2.0 / blades + smear[h]);
      p.hitSin[h] = kHits[h].weight * std::sin(n * kHits[h].place * 2.0 / blades + smear[h]);
    }
    partials_.push_back(p);
  }
}

// The aft rotor chops the front rotor's wakes. Order m1 B + m2 B then radiates
// through J_(m1-m2)B, which is large even on the axis. Eight harmonics at a time.
void Propeller::chopWakes(double mach) {
  const auto blades = static_cast<std::size_t>(spec_.blades);
  for (std::size_t from = 1; from < chops_.size(); from += 8) {
    std::array<double, 8> x;
    for (std::size_t i = 0; i < 8; ++i) x[i] = static_cast<double>((from + i) * blades) * mach;
    const std::span rows = std::span(bessel_).first((from + 7) * blades);  // m2 - m1 stays below their sum
    besselRows<8>(0, x, rows);
    for (std::size_t i = 0; i < 8 && from + i < chops_.size(); ++i) {
      const std::size_t sum = from + i;
      chops_[sum] = 0.0;
      for (std::size_t m1 = 1; 2 * m1 <= sum; ++m1) {
        const std::size_t m2 = sum - m1;
        const double pair = m1 == m2 ? 1.0 : 2.0;  // (m1, m2) and (m2, m1) radiate alike
        chops_[sum] += pair * wakes_[m1] * wakes_[m2] * std::abs(rows[(m2 - m1) * blades][i]);
      }
    }
  }
}

void Propeller::evaluatePartials(const PropellerState& s) {
  const double omega = std::abs(s.omega);
  const double radius = 0.5 * spec_.diameter;
  const double sinAxis = std::sqrt(std::max(0.0, 1.0 - s.cosAxis * s.cosAxis));
  const double flightMach = s.airspeed / kSoundSpeed;
  const double convective = 1.0 / std::max(0.3, 1.0 - flightMach * s.cosAxis);
  const double tipMach = omega * radius / kSoundSpeed;
  const int rotors = spec_.contraRotating ? 2 : 1;
  // Component of thrust along the line of sight, corrected for forward flight.
  const double axialThrust = s.thrust * s.cosAxis * convective;

  // A parked propeller swallows its own recirculation, the ground vortex and
  // every passing eddy; in flight the inflow is far cleaner.
  const double parked = 1.0 - clamp01(s.airspeed / 40.0);
  const double distortion = spec_.inflowDistortion * lerp(0.22, 1.0, parked);
  // An aft rotor lives in the turbulent wakes of the front one, parked or not.
  // Those eddies are fractions of a chord across: they shake the high orders and
  // leave the low ones clean.
  constexpr double kWake = 0.6;
  const double wakeEddies = spec_.contraRotating ? kWake : 0.0;
  const double meanRadius = 0.8 * radius;
  const double drag = omega > 1.0 ? s.torque * kSoundSpeed / (omega * square(meanRadius)) : 0.0;
  const double bladeForce = std::abs(s.thrust) + 0.5 * std::abs(drag);

  // An eddy drawn into the disc is stretched and then cut several times over, so
  // the blades answer in step for a while: tones with skirts. Fine eddies pass
  // sooner than big ones, and the skirts widen with the order until neighbours
  // touch and the buzz turns into a roar (Hanson; Paterson & Amiet).
  const double inflow = 0.5 * s.airspeed + std::sqrt(0.25 * square(s.airspeed) + std::abs(s.thrust) / rotors / (2.0 * kAirDensity * kPi * square(radius)));
  const double stretch = lerp(1.0, 3.5, parked);
  const double skirt = inflow / (kTwoPi * meanRadius * stretch);  // Hz per wake harmonic
  double choppedPower = 0.0;
  double own = spec_.blades * (1.0 - std::min(0.85, 0.8 * tipMach * sinAxis));  // wake harmonic
  for (Swarm& w : swarms_) {
    w.life = std::clamp(kLife / (0.4 + skirt * own), 5.0 * kBlock * kDt, 2.0);
    own *= 3.0;
  }

  const double mach = 0.8 * tipMach * sinAxis;
  if (spec_.contraRotating) chopWakes(mach);

  // Below its argument's reach a Bessel function dies exponentially: how fast, per order.
  std::array<double, kElements> reach, dying{};
  for (std::size_t i = 0; i < kElements; ++i) {
    reach[i] = elements_[i].station * tipMach * sinAxis * convective;
    if (reach[i] >= 1.0) continue;
    const double decay = std::acosh(1.0 / std::max(reach[i], 1e-6));
    dying[i] = decay - std::tanh(decay);
  }

  for (Partial& p : partials_) {
    const int n = p.order;
    const double freq = n * omega;
    p.steadyCos = p.steadySin = p.unsteady = p.clash = 0.0;
    if (omega < 1.0 || freq > 0.9 * kPi * kSampleRate) continue;
    const double common = freq / (kTwoPi * kSoundSpeed) * convective;  // peak Pa per N at 1 m

    // Steady sources, blade element by blade element.
    double loading = 0.0;
    double thickness = 0.0;
    std::array<std::array<double, kElements>, 1> bessel{};
    if (n * dying.back() <= 16.0) {
      std::array<double, kElements> argument;
      for (std::size_t i = 0; i < kElements; ++i) argument[i] = n * reach[i];
      besselRows<kElements>(n, argument, bessel);
    }
    for (std::size_t i = 0; i < kElements; ++i) {
      if (n * dying[i] > 16.0) continue;
      const Element& e = elements_[i];
      const double r = e.station * radius;
      // Sources spread along the chord stop adding in phase at high frequency.
      const double half = 0.5 * n * e.chord / r * convective;
      const double chordwiseLoad = half < 0.05 ? 1.0 : std::sin(half) / half;
      const double chordwiseVolume = half < 0.05 ? 1.0 : 3.0 / square(half) * (chordwiseLoad - std::cos(half));
      const double elementDrag = s.torque * e.loadShare * kSoundSpeed / (omega * r * r);
      loading += common * (elementDrag - axialThrust * e.loadShare) * bessel[0][i] * chordwiseLoad;
      thickness += kAirDensity * freq * freq * rotors * spec_.blades * e.volume / kTwoPi * bessel[0][i] * convective * square(convective) * chordwiseVolume;
    }

    // Loading noise is the time derivative of a force and thickness noise the
    // second derivative of a volume, hence the quarter-cycle between them.
    p.steadyCos = p.fade * (thickness * p.meanCos - loading * p.meanSin);
    p.steadySin = p.fade * (loading * p.meanCos + thickness * p.meanSin);
    if (!p.bladeOrder) continue;

    // Load fluctuations at wake harmonic q fall off as 1/q, and the q that
    // couples best into order n is n (1 - M sin). The two cancel, which leaves
    // the nearly level run of overtones that parked propellers really have.
    const double q = std::max(0.6, n * (1.0 - std::min(0.85, mach)));
    const double chordAngle = n * spec_.chord / meanRadius;
    p.unsteady = common * bladeForce * std::hypot(distortion, wakeEddies * chordAngle / std::hypot(chordAngle, 4.0)) * 0.075 / (q * std::sqrt(1.0 + square(chordAngle / 2.6)));
    if (spec_.contraRotating) {
      const double compact = 1.0 / (1.0 + square(chordAngle / 3.0));
      p.clash = common * bladeForce * compact * 0.05 * chops_[static_cast<std::size_t>(n / spec_.blades)];
    }
    // Wakes have soft edges, so what stays in place fades with frequency; a vortex
    // that the next blade runs into has hard ones. The energy is the same for all.
    const double fixed = (1.0 - spec_.whack) * kFixed * std::exp(-freq / (kTwoPi * 420.0)) + square(p.together);
    p.fixedShare = std::sqrt(1.6 * fixed);
    p.gustShare = std::sqrt(1.6 * (1.0 - fixed));
    // Eddies smaller than the blade is thick no longer shake it as a whole.
    const double sharp = p.fade / (1.0 + square(freq / (kTwoPi * 2500.0)));
    p.unsteady *= sharp;
    p.clash *= sharp;
  }

  // The series of eddy tones does not end where the partials do. What is left of
  // it, too blurred to hear as tones, is a band of noise. Lines a blade rate
  // apart fall as 1/f here, so an octave holds as much as below. The open air has
  // fewer eddies this small than a blade wake; half as many suits the recordings.
  const double bladeRate = spec_.blades * omega / kTwoPi;
  if (omega > 1.0) {
    const double order = 4000.0 * kTwoPi / omega;
    const double line = 4000.0 / kSoundSpeed * bladeForce * std::hypot(0.5 * distortion, wakeEddies) * 0.075 / (order * (1.0 - std::min(0.85, 0.8 * tipMach * sinAxis)) * std::sqrt(1.0 + square(order * spec_.chord / meanRadius / 2.6)));
    // Eddies smaller than the blade is thick wash over it without a shove.
    const double finest = 0.35 * omega * meanRadius / (spec_.thickness * spec_.chord + 1e-4);
    choppedPower = 0.5 * 1.6 * square(line) * 9700.0 / bladeRate;  // as dense at 4 kHz as the lines would be
    blunt_.setCutoff(std::clamp(finest, 500.0, 8000.0));
  }
  choppedLevel_.to(std::sqrt(choppedPower));

  // Trailing-edge noise: power grows with V^5 (Ffowcs Williams & Hall), level
  // and pitch set by the Brooks-Pope-Marcolini correlation. Parked blades are
  // part stalled and hiss about 6 dB louder.
  const double tip = omega * radius;
  const double selfNoise = 1.1 * std::pow(tip / 240.0, 2.5) * std::sqrt(rotors * spec_.blades * spec_.chord * radius / 0.3);
  const double dipole = 0.45 + 0.55 * std::abs(s.cosAxis);
  swishLevel_.to(spec_.broadband * selfNoise * dipole * (1.0 + parked));
  swish_.set(std::clamp(4.0 * tip / spec_.chord, 40.0, 6000.0), 0.40);

  // Each blade is loud while it sweeps towards the listener and soft while it
  // recedes: (1 - M cos)^-4 in power, summed over the blades. Two blades chop,
  // six barely ripple.
  const double sweepMach = std::min(0.75, 0.85 * tipMach * sinAxis);
  constexpr int kSteps = 32;
  std::array<double, kSteps> envelope{};
  double mean = 0.0;
  for (int i = 0; i < kSteps; ++i) {
    double power = 0.0;
    for (int b = 0; b < spec_.blades; ++b) power += std::pow(1.0 - sweepMach * std::cos(kTwoPi * (b + static_cast<double>(i) / kSteps) / spec_.blades), -4.0);
    envelope[i] = std::sqrt(power);
    mean += power / kSteps;
  }
  for (double& e : envelope) e /= std::sqrt(mean);
  for (std::size_t k = 0; k < sweep_.size(); ++k) {
    double a = 0.0;
    for (int i = 0; i < kSteps; ++i) a += envelope[i] * std::cos(kTwoPi * static_cast<double>(k) * i / kSteps) * (k == 0 ? 1.0 : 2.0) / kSteps;
    sweep_[k].to(a);
  }
}

bool Propeller::changed(const PropellerState& s) const {
  const auto moved = [](double a, double b, double relative, double floor) {
    return std::abs(a - b) > relative * std::abs(b) + floor;
  };
  return moved(s.omega, evaluated_.omega, 0.002, 0.01) || moved(s.thrust, evaluated_.thrust, 0.01, 1.0) ||
         moved(s.torque, evaluated_.torque, 0.01, 1.0) || std::abs(s.cosAxis - evaluated_.cosAxis) > 0.008 ||
         std::abs(s.airspeed - evaluated_.airspeed) > 0.5;
}

// Each eddy swells and fades as it is drawn through the disc, and stays where it
// is meanwhile: a short run of blows, in step with the blades, that differs from
// the next run in strength, place and sign.
void Propeller::moveEddies() {
  std::fill(gust_.begin(), gust_.end(), 0.0F);
  for (Swarm& w : swarms_) {
    const double norm = std::sqrt(8.0 / (3.0 * static_cast<double>(w.eddies.size())));  // bells of random height, unit power
    Block progress{}, bell, unused;  // of each eddy; there are at most 64 in a swarm
    for (std::size_t i = 0; i < w.eddies.size(); ++i) {
      Eddy& e = w.eddies[i];
      e.age += kBlock * kDt;
      if (e.age >= e.life) {
        const bool first = e.life == 0.0;
        e.life = w.life * rng_.range(0.6, 1.4);
        e.age = first ? e.life * rng_.uniform() : 0.0;
        e.strength = norm * rng_.gauss();
        const double place = rng_.range(0.0, kTwoPi);  // as an angle of blade passage
        for (std::size_t from = 0; from < w.reach.size(); from += kBlock) {
          Block cosine, sine;
          cosSin(place * static_cast<double>(w.lowest + from), place, cosine, sine);
          for (std::size_t m = from; m < std::min(from + kBlock, w.reach.size()); ++m) {
            e.shake[2 * m] = static_cast<float>(w.reach[m] * cosine[m - from]);
            e.shake[2 * m + 1] = static_cast<float>(w.reach[m] * sine[m - from]);
          }
        }
      }
      progress[i] = kTwoPi * e.age / e.life;
    }
    cosSin(progress, bell, unused);

    // Most of the work on a big propeller is this sum of 124 eddies times up to 80
    // harmonics. Hence four at once, and in single precision.
    float* gust = &gust_[2 * w.lowest];
    for (std::size_t i = 0; i < w.eddies.size(); i += 4) {
      std::array<const float*, 4> shake;
      std::array<float, 4> swell;
      for (std::size_t k = 0; k < 4; ++k) {
        const Eddy& e = w.eddies[i + k];
        shake[k] = e.shake.data();
        swell[k] = static_cast<float>(e.strength * (0.5 - 0.5 * bell[i + k]));
      }
      for (std::size_t m = 0; m < 2 * w.reach.size(); ++m)
        gust[m] += swell[0] * shake[0][m] + swell[1] * shake[1][m] + swell[2] * shake[2][m] + swell[3] * shake[3][m];
    }
  }
}

void Propeller::update(const PropellerState& state) {
  if (blocksUntilUpdate_-- <= 0 && (!primed_ || changed(state))) {
    blocksUntilUpdate_ = kUpdateInterval;
    evaluated_ = state;
    evaluatePartials(state);
  } else {
    for (Ramp* r : {&swishLevel_, &choppedLevel_}) r->to(r->target());
    for (Ramp& r : sweep_) r.to(r.target());
  }

  if (spec_.contraRotating) secondRotorPhase_ = 0.9 * rotorPhaseDrift_.step(rng_);

  std::array<double, kHits.size()> hit{};
  for (std::size_t h = 0; h < hit.size(); ++h) hit[h] = std::exp(0.15 * hitDrift_[h].step(rng_));  // some land harder than others
  moveEddies();
  // Half the angle between the two rotors as each partial sees it. From one partial to
  // the next it grows by one shaft order's worth, or by one blade harmonic's.
  const double harmonicTurn = 0.5 * secondRotorPhase_, orderTurn = harmonicTurn / spec_.blades;
  const std::array<double, 2> stepCos = {std::cos(orderTurn), std::cos(harmonicTurn)}, stepSin = {std::sin(orderTurn), std::sin(harmonicTurn)};
  double turnCos = 1.0, turnSin = 0.0;
  int order = 0;
  for (Partial& p : partials_) {
    const std::size_t far = p.order == order + 1 ? 0 : 1;
    order = p.order;
    const double next = turnCos * stepCos[far] - turnSin * stepSin[far];
    turnSin = turnSin * stepCos[far] + turnCos * stepSin[far];
    turnCos = next;
    if (!primed_) p.smoothCos = p.steadyCos, p.smoothSin = p.steadySin, p.smoothUnsteady = p.unsteady, p.smoothClash = p.clash;
    const auto follow = [](double& smooth, double wanted) { smooth = flushed(smooth + 0.12 * (wanted - smooth)); };
    follow(p.smoothCos, p.steadyCos), follow(p.smoothSin, p.steadySin), follow(p.smoothUnsteady, p.unsteady), follow(p.smoothClash, p.clash);
    double c = p.smoothCos;
    double s = p.smoothSin;
    if (spec_.contraRotating) {  // vector sum of two rotors sharing the load
      const double re = square(turnCos), im = turnCos * turnSin;
      const double c2 = c * re - s * im;
      s = s * re + c * im;
      c = c2;
    }
    if (p.bladeOrder) {
      const auto m = static_cast<std::size_t>(p.order / spec_.blades);
      const double gustCos = gust_[2 * m], gustSin = gust_[2 * m + 1];
      double wakeCos = 0.0, wakeSin = 0.0;
      for (std::size_t h = 0; h < hit.size(); ++h) wakeCos += hit[h] * p.hitCos[h], wakeSin += hit[h] * p.hitSin[h];
      c += p.smoothUnsteady * (p.fixedShare * wakeCos + p.gustShare * gustCos);
      s += p.smoothUnsteady * (p.fixedShare * wakeSin + p.gustShare * gustSin);
      if (spec_.contraRotating) {
        // Clockwork, but for the slow drift of one rotor against the other and for
        // the eddies, which bend the wakes on their way from the first to the second.
        const double re = 0.7 * (wakeCos + gustCos), im = 0.7 * (wakeSin + gustSin);
        c += p.smoothClash * (re * turnCos - im * turnSin);
        s += p.smoothClash * (im * turnCos + re * turnSin);
      }
    }
    const bool slow = p.order <= 4 * spec_.blades;
    Overtones& tones = slow ? shaftTones_ : bladeTones_;
    const auto place = static_cast<std::size_t>(slow ? p.order : p.order / spec_.blades);
    if (!primed_) tones.to(place, c, s);
    tones.to(place, c, s);
  }
  primed_ = true;
}

Block Propeller::render(const Block& shaftAngle) {
  Block out{}, angle, cosine, sine;
  cosSin(shaftAngle, cosine, sine);
  shaftTones_.addTo(out, cosine, sine);
  for (std::size_t n = 0; n < kBlock; ++n) angle[n] = spec_.blades * shaftAngle[n];
  cosSin(angle, cosine, sine);
  bladeTones_.addTo(out, cosine, sine);

  for (std::size_t n = 0; n < kBlock; ++n) {
    const double c = cosine[n];
    const double sweep = sweep_[0].tick() + sweep_[1].tick() * c + sweep_[2].tick() * (2.0 * c * c - 1.0) + sweep_[3].tick() * (4.0 * c * c - 3.0) * c;
    // The higher band swings further: a blade that approaches is raised in pitch too.
    const double broad = swishLevel_.tick() * swish_.tick(rng_) + choppedLevel_.tick() * blunt_.low(chopped_.tick(rng_)) * std::max(0.0, sweep);
    out[n] += broad * sweep;
  }
  return out;
}

}  // namespace aero
