#include "PianoBoard.h"

#include <cmath>
#include <complex>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kMass = 9.0;            // kg
constexpr double kLoss = 0.02;           // 損失係数
constexpr double kSpacing = 19.5;        // 共振の間隔 Hz(約 1.1 kHz より上の変化は省いた近似)
constexpr double kWidth = 1.39, kHeight = 0.91;  // m
constexpr double kHighest = 10000.0;     // Hz
constexpr double kSound = 343.0;         // 音速 m/s
constexpr int kRings = 6, kAround = 16;  // 向きの平均の細かさ

// ∫0..1 sin(mπu) e^{iκu} du
std::complex<double> edge(int m, double kappa) {
    const double root = m * kPi, bottom = root * root - kappa * kappa;
    if (std::fabs(bottom) < 1e-6) return {0.0, kappa > 0 ? 0.5 : -0.5};
    const double sign = m % 2 ? -1.0 : 1.0;
    return root * (1.0 - sign * std::polar(1.0, kappa)) / bottom;
}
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

// 広い壁にはめた板の遠くの音(レイリー積分)。モードごとの打ち消し合いがここから出る。
// 重みはそのモードの共振の高さで計算する。
void PianoBoard::listen(const Direction& left, const Direction& right) {
    const auto weight = [](const Mode& mode, const Direction& d) {
        const double k = mode.omega / kSound * std::sin(d.theta);
        // 壁が無いと低い音は表と裏で打ち消し合う。同じ面積の円板の低音の理論(壁なし ÷ 壁あり = 4ka/3π)。
        const double x = 4 * mode.omega / kSound * std::sqrt(kWidth * kHeight / kPi) / (3 * kPi);
        const double open = x / std::sqrt(1 + x * x);
        return open * edge(mode.m, k * std::cos(d.phi) * kWidth) * edge(mode.n, k * std::sin(d.phi) * kHeight);
    };
    for (Mode& m : modes_) {
        // 1方向だけで拾うと、打ち消し合う向きの倍音が消える。大きさは前の半球の平均、位相は聞く向きから取る。
        double power = 0, area = 0;
        for (int i = 0; i < kRings; ++i) {
            const double theta = (i + 0.5) * kPi / 2 / kRings;
            for (int j = 0; j < kAround; ++j) {
                power += std::sin(theta) * std::norm(weight(m, {theta, 2 * kPi * j / kAround}));
                area += std::sin(theta);
            }
        }
        const double size = std::sqrt(power / area);
        const auto l = std::polar(size, std::arg(weight(m, left))), r = std::polar(size, std::arg(weight(m, right)));
        m.left = l.real();
        m.leftTurn = l.imag();
        m.right = r.real();
        m.rightTurn = r.imag();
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
        const double turned = -m.omega * m.v;
        l += m.left * acceleration + m.leftTurn * turned;
        r += m.right * acceleration + m.rightTurn * turned;
        m.force = 0;
    }
    left = static_cast<float>(l);
    right = static_cast<float>(r);
}

}  // namespace dropa
