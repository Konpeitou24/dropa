#include "PianoString.h"

#include <cmath>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kYoung = 2.0e11;        // 鋼のヤング率 Pa
// 弦そのもので失う分(Valette–Cuesta の式)。定数は Issanchou ら 2017 がギターの弦に合わせた値(仮)
constexpr double kAirViscosity = 1.8e-5;  // kg/(m s)
constexpr double kAirDensity = 1.2;       // kg/m^3
constexpr double kViscoelastic = 4.5e-3;  // 曲げの損失角
constexpr double kThermal = 2.03e-4;      // 周波数によらない 1/Q
constexpr double kMostBridge = 0.9;      // 1本弦で、減衰のうち駒へ逃げる割合の上限(仮の値)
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
    // 芯の太さは硬さ κ から逆算する(κ^2 = E I / 線密度)
    const double thick = std::pow(64.0 * std::pow(spec.stiffness, 2) * density / (kPi * kYoung), 0.25);
    for (int k = 1;; ++k) {
        const double beta = k * kPi / spec.length;
        const double omega = std::sqrt(wave * wave * beta * beta + std::pow(spec.stiffness * beta * beta, 2));
        if (omega >= 2 * kPi * limit_) break;
        const double loss = spec.lossConstant + spec.lossSquare * beta * beta;
        // b1, b2 は Bensa らがグランドピアノで1音分の弦をまとめて測った減り方(全体)。
        // 弦と空気で失う分は式で出すが、測った全体は超えない。駒へ逃げる速さは Re Y × 張力 / 長さ。
        const double hz = omega / (2 * kPi);
        const double air = kPi / density * (kAirViscosity + thick * std::sqrt(kPi * kAirViscosity * kAirDensity * hz));
        const double bend = 4 * std::pow(kPi * hz, 3) * std::pow(spec.stiffness, 2) * kViscoelastic / std::pow(wave, 4);
        const int strings = spec.strings;
        const double inside = std::fmin(air + bend + kPi * hz * kThermal, loss * (strings > 1 ? 1.0 : 1.0 - kMostBridge));
        const double most = loss * (strings > 1 ? 1.0 / strings : kMostBridge);
        const double out = std::fmin(mobility(hz) * tension / spec.length, most);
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
        const int count = static_cast<int>(modes_.size());
        while (l.pairs + n < count && modes_[l.pairs].frequency + modes_[l.pairs + n].frequency < limit_) ++l.pairs;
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
        Long& l = long_[n - 1];
        // 一番重い所。4つずつ足すと、足し算の順番待ちが減って速い。
        const double* x = slopes_.data();
        const double* y = x + n;
        double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        int k = 0;
        for (; k + 4 <= l.pairs; k += 4) {
            s0 += x[k] * y[k];
            s1 += x[k + 1] * y[k + 1];
            s2 += x[k + 2] * y[k + 2];
            s3 += x[k + 3] * y[k + 3];
        }
        for (; k < l.pairs; ++k) s0 += x[k] * y[k];
        double pairs = 2 * ((s0 + s1) + (s2 + s3));  // 番号の差が n の組。下で和が n の組を足す
        for (int k = 1; k < n && n - k <= count && k <= count; ++k)
            if (modes_[k - 1].frequency + modes_[n - k - 1].frequency < limit_)
                pairs += slopes_[k - 1] * slopes_[n - k - 1];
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
