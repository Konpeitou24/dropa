#include "PianoBoard.h"

#include <cmath>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kMass = 9.0;            // kg
constexpr double kLoss = 0.02;           // 損失係数
constexpr double kSpacing = 19.5;        // 共振の間隔 Hz(約 1.1 kHz より上の変化は省いた近似)
constexpr double kWidth = 1.39, kHeight = 0.91;  // m
constexpr double kHighest = 10000.0;     // Hz
constexpr double kRadiationCorner = 200.0;  // これより下は空気へ出にくい(仮の値)
}

PianoBoard::PianoBoard(double sampleRate) : dt_(1.0 / sampleRate) {
    // 四辺を支えた板: f = c ((m/Lx)^2 + (n/Ly)^2)。c は共振の間隔に合わせる。
    const double c = kPi * kWidth * kHeight * kSpacing / 4.0;
    for (int m = 1; c * std::pow(m / kWidth, 2) < kHighest; ++m)
        for (int n = 1;; ++n) {
            const double hz = c * (std::pow(m / kWidth, 2) + std::pow(n / kHeight, 2));
            if (hz >= kHighest) break;
            Mode mode{};
            mode.m = m;
            mode.n = n;
            mode.omega = 2 * kPi * hz;
            mode.sigma = mode.omega * kLoss / 2;
            const double decay = std::exp(-mode.sigma * dt_);
            mode.a = decay * std::cos(mode.omega * dt_);
            mode.b = decay * std::sin(mode.omega * dt_);
            modes_.push_back(mode);
        }
}

PianoBoard::Point PianoBoard::point(double x, double y) const {
    Point p;
    for (const Mode& m : modes_) p.shape.push_back(std::sin(m.m * kPi * x) * std::sin(m.n * kPi * y));
    return p;
}

double PianoBoard::mobility(const Point& at, double hz) const {
    const double w = 2 * kPi * hz, modalMass = kMass / 4;
    double sum = 0;
    for (size_t i = 0; i < modes_.size(); ++i) {
        const Mode& m = modes_[i];
        const double stiff = m.omega * m.omega - w * w, damp = 2 * m.sigma * w;
        sum += at.shape[i] * at.shape[i] / modalMass * damp * w / (stiff * stiff + damp * damp);
    }
    return sum;
}

void PianoBoard::listen(const Point& left, const Point& right) {
    for (size_t i = 0; i < modes_.size(); ++i) {
        const double r = std::pow(modes_[i].omega / (2 * kPi * kRadiationCorner), 2);
        modes_[i].left = left.shape[i] * r / (1 + r);
        modes_[i].right = right.shape[i] * r / (1 + r);
    }
}

void PianoBoard::drive(const Point& bridge, double force) {
    for (size_t i = 0; i < modes_.size(); ++i) modes_[i].force += force * bridge.shape[i] / (kMass / 4);
}

// 音は板の加速度。押し続ける力は音にならないように、力の直接の項も足す。
void PianoBoard::tick(float& left, float& right) {
    double l = 0, r = 0;
    for (Mode& m : modes_) {
        const double v = m.v + m.force * dt_;
        const double q = m.a * m.q + m.b * v;
        m.v = m.a * v - m.b * m.q;
        m.q = q;
        const double acceleration = m.force - m.omega * m.q - 2 * m.sigma * m.v;
        l += m.left * acceleration;
        r += m.right * acceleration;
        m.force = 0;
    }
    left = static_cast<float>(l);
    right = static_cast<float>(r);
}

}  // namespace dropa
