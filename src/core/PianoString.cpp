#include "PianoString.h"

#include <cmath>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
}

PianoString::PianoString(const PianoStringSpec& spec, double sampleRate)
    : spec_(spec), dt_(1.0 / (sampleRate * kOversample)) {
    const double wave = 2.0 * spec.length * spec.f0;
    const double tension = wave * wave * spec.mass / spec.length;
    const double base = kPi * spec.stiffness / (wave * spec.length);
    inharmonicity_ = base * base;
    const double modalMass = spec.mass / 2.0;
    for (int k = 1;; ++k) {
        const double beta = k * kPi / spec.length;
        const double omega = std::sqrt(wave * wave * beta * beta + std::pow(spec.stiffness * beta * beta, 2));
        if (omega >= kPi * sampleRate * 0.9) break;  // 出力の帯域の外は持たない
        const double decay = std::exp(-(spec.lossConstant + spec.lossSquare * beta * beta) * dt_);
        Mode mode{};
        mode.a = decay * std::cos(omega * dt_);
        mode.b = decay * std::sin(omega * dt_);
        const double whole = std::exp(-(spec.lossConstant + spec.lossSquare * beta * beta) * dt_ * kOversample);
        mode.c = whole * std::cos(omega * dt_ * kOversample);
        mode.d = whole * std::sin(omega * dt_ * kOversample);
        mode.kick = std::sin(k * kPi * spec.strike) * dt_ / (modalMass * omega);
        mode.shape = std::sin(k * kPi * spec.strike);
        mode.bridge = tension * beta * (1.0 + inharmonicity_ * k * k) * (k % 2 ? 1.0 : -1.0);
        modes_.push_back(mode);
    }
}

void PianoString::strike(double speed) {
    double at = 0;
    for (const Mode& mode : modes_) at += mode.shape * mode.q;
    hammer_ = at;
    speed_ = speed;
    contact_ = 0;
    striking_ = true;
}

double PianoString::step(double force) {
    double bridge = 0;
    for (Mode& m : modes_) {
        const double v = m.v + m.kick * force;
        const double q = m.a * m.q + m.b * v;
        m.v = m.a * v - m.b * m.q;
        m.q = q;
        bridge += m.bridge * q;
    }
    return bridge;
}

void PianoString::render(float* bridge, int frames) {
    for (int n = 0; n < frames; ++n) {
        double out = 0;
        if (!striking_) {  // 力が無い間は、回転をまとめて進めても同じ結果になる
            for (Mode& m : modes_) {
                const double q = m.c * m.q + m.d * m.v;
                m.v = m.c * m.v - m.d * m.q;
                m.q = q;
                out += m.bridge * q;
            }
            bridge[n] = static_cast<float>(out);
            continue;
        }
        for (int i = 0; i < kOversample; ++i) {
            double force = 0;
            if (striking_) {
                double string = 0;
                for (const Mode& m : modes_) string += m.shape * m.q;
                const double felt = hammer_ - string;
                if (felt > 0) {
                    force = spec_.feltStiffness * std::pow(felt, spec_.feltExponent);
                    contact_ += dt_;
                } else if (speed_ < 0) {
                    striking_ = false;  // 跳ね返って離れた
                }
                speed_ -= dt_ * force / spec_.hammerMass;
                hammer_ += dt_ * speed_;
            }
            out += step(force);
        }
        bridge[n] = static_cast<float>(out / kOversample);
    }
}

}  // namespace dropa
