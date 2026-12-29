#include "PianoString.h"

#include <cmath>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kYoung = 2.0e11;        // 鋼のヤング率 Pa
constexpr double kMostBridge = 0.9;      // 弦1本の減衰のうち駒へ逃げる割合の上限(仮の値)
constexpr double kLongDecay = 10.0;      // 縦振動の減衰 1/s(時定数 0.1 秒)
constexpr int kLongModes = 10;           // 縦振動のモード数(論文では約10)
}

PianoString::PianoString(const PianoStringSpec& spec, double sampleRate, int oversample, double cents,
                         const PianoMobility& mobility) {
    const double dt = 1.0 / (sampleRate * oversample), sample = 1.0 / sampleRate;
    const double wave = 2.0 * spec.length * spec.f0 * std::pow(2.0, cents / 1200.0);
    const double density = spec.mass / spec.length;
    const double tension = wave * wave * density;
    const double base = kPi * spec.stiffness / (wave * spec.length);
    inharmonicity_ = base * base;
    limit_ = sampleRate * 0.45;  // 出力の帯域の外は持たない
    const double modalMass = spec.mass / 2.0;
    for (int k = 1;; ++k) {
        const double beta = k * kPi / spec.length;
        const double omega = std::sqrt(wave * wave * beta * beta + std::pow(spec.stiffness * beta * beta, 2));
        if (omega >= 2 * kPi * limit_) break;
        const double loss = spec.lossConstant + spec.lossSquare * beta * beta;
        // 駒へ逃げる速さは Re Y × 張力 / 長さ。論文の減衰 b1, b2 はそれを含む値なので中に収める。
        const double out = std::fmin(mobility(omega / (2 * kPi)) * tension / spec.length, loss * kMostBridge);
        const double inside = loss - out;
        PianoMode m{};
        const double fine = std::exp(-inside * dt), whole = std::exp(-inside * sample);
        m.a = fine * std::cos(omega * dt);
        m.b = fine * std::sin(omega * dt);
        m.c = whole * std::cos(omega * sample);
        m.d = whole * std::sin(omega * sample);
        m.shape = std::sin(k * kPi * spec.strike);
        m.kick = m.shape * dt / (modalMass * omega);
        m.bridge = tension * beta * (1.0 + inharmonicity_ * k * k) * (k % 2 ? 1.0 : -1.0);
        m.slope = beta;
        m.frequency = omega / (2 * kPi);
        m.bridgeLoss = out;
        modes_.push_back(m);
    }
    slopes_.resize(modes_.size());
    // 芯の太さは硬さ κ から逆算する(κ^2 = E I / 線密度)
    const double core = std::pow(64.0 * std::pow(spec.stiffness, 2) * density / (kPi * kYoung), 0.25);
    axial_ = kYoung * kPi * core * core / 4.0;
    const double fast = std::sqrt(axial_ / density);
    longitudinalF0_ = fast / (2.0 * spec.length);
    for (int n = 1; n <= kLongModes && n * longitudinalF0_ < limit_; ++n) {
        const double beta = n * kPi / spec.length, omega = fast * beta;
        const double decay = std::exp(-kLongDecay * sample);
        Long l{};
        l.a = decay * std::cos(omega * sample);
        l.b = decay * std::sin(omega * sample);
        l.compliance = 1.0 / (modalMass * omega * omega);
        l.force = -axial_ * beta * spec.length / 8.0;
        l.bridge = axial_ * beta * (n % 2 ? -1.0 : 1.0);
        long_.push_back(l);
    }
}

double PianoString::displacement() const {
    double y = 0;
    for (const PianoMode& m : modes_) y += m.shape * m.q;
    return y;
}

double PianoString::step(double force) {
    double bridge = 0;
    for (PianoMode& m : modes_) {
        const double v = m.v + m.kick * force;
        const double q = m.a * m.q + m.b * v;
        m.v = m.a * v - m.b * m.q;
        m.q = q;
        bridge += m.bridge * q;
    }
    return bridge;
}

double PianoString::advance() {
    double bridge = 0;
    for (PianoMode& m : modes_) {
        const double q = m.c * m.q + m.d * m.v;
        m.v = m.c * m.v - m.d * m.q;
        m.q = q;
        bridge += m.bridge * q;
    }
    return bridge;
}

double PianoString::longitudinal() {
    const int count = static_cast<int>(modes_.size());
    double stretch = 0;
    for (int k = 0; k < count; ++k) {
        slopes_[k] = modes_[k].q * modes_[k].slope;
        if (2 * modes_[k].frequency < limit_) stretch += slopes_[k] * slopes_[k];
    }
    double tension = axial_ / 4.0 * stretch;  // 弦全体が一様に張る分
    for (int n = 1; n <= static_cast<int>(long_.size()); ++n) {
        double pairs = 0;  // 番号の差が n、和が n になる組
        for (int k = 0; k + n < count; ++k) {
            if (modes_[k].frequency + modes_[k + n].frequency >= limit_) break;
            pairs += 2 * slopes_[k] * slopes_[k + n];
        }
        for (int k = 1; k < n && n - k <= count && k <= count; ++k)
            if (modes_[k - 1].frequency + modes_[n - k - 1].frequency < limit_)
                pairs += slopes_[k - 1] * slopes_[n - k - 1];
        Long& l = long_[n - 1];
        const double rest = l.force * pairs * l.compliance;
        l.u -= rest - l.rest;
        l.rest = rest;
        const double u = l.a * l.u + l.b * l.v;
        l.v = l.a * l.v - l.b * l.u;
        l.u = u;
        tension += l.bridge * u;
    }
    return tension;
}

}  // namespace dropa
