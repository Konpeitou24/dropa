#include "GuitarString.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kScale = 0.648;      // 弦長 m(25.5 インチ)
constexpr double kYoung = 2.0e11;     // 鋼
constexpr double kSteel = 7850.0;
constexpr double kWound = 0.9;        // 巻弦の重さ ÷ 同じ外径の鋼の棒(仮の値)
constexpr double kAirViscosity = 1.8e-5, kAirDensity = 1.2;
constexpr double kViscoelastic = 4.5e-3, kThermal = 2.03e-4;  // Issanchou ら 2017
constexpr double kAperture = 0.025;   // ピックアップが拾う幅 m(仮の値)
constexpr double kInch = 0.0254;

double sinc(double x) { return std::fabs(x) < 1e-9 ? 1.0 : std::sin(x) / x; }
}

GuitarStringSpec guitarString(int index) {
    static const double hz[6] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
    static const double gauge[6] = {0.046, 0.036, 0.026, 0.017, 0.013, 0.010};
    const double d = gauge[index] * kInch;
    // 4〜6弦は巻弦。芯の径は仮の値
    return {hz[index], d, index < 3 ? d * 0.4 : d};
}

void addGuitarNote(std::vector<float>& out, double sampleRate, const GuitarStringSpec& s,
                   const GuitarPluck& pluck, double pickup, int start, int end) {
    const bool wound = s.core < s.diameter;
    const double mass = kSteel * kPi * s.diameter * s.diameter / 4 * (wound ? kWound : 1.0);  // kg/m
    const double wave = 2 * kScale * s.openHz;  // 押さえても波の速さは同じ
    const double length = kScale * std::pow(2.0, -pluck.fret / 12.0);
    const double stiffness2 = kYoung * kPi * std::pow(s.core, 4) / 64 / mass;  // κ^2
    const double height = 0.002 * pluck.velocity;  // 弾く前に引っぱる量 m
    const double beta = std::clamp(pluck.position / length, 0.02, 0.5);
    end = std::min<int>(end, static_cast<int>(out.size()));
    const int fade = static_cast<int>(sampleRate * 0.006);  // 弦を止める指の速さ

    for (int k = 1;; ++k) {
        const double b = k * kPi / length;
        const double omega = std::sqrt(wave * wave * b * b + stiffness2 * std::pow(b, 4));
        const double hz = omega / (2 * kPi);
        if (hz >= std::min(12000.0, sampleRate * 0.45)) break;
        const double shape = 2 * height * std::sin(k * kPi * beta) / (k * k * kPi * kPi * beta * (1 - beta)) *
                             sinc(b * pluck.width / 2);
        const double heard = std::sin(b * pickup) * sinc(b * kAperture / 2);
        const double air = kPi / mass * (kAirViscosity + s.diameter * std::sqrt(kPi * kAirViscosity * kAirDensity * hz));
        const double bend = 4 * std::pow(kPi * hz, 3) * stiffness2 * kViscoelastic / std::pow(wave, 4);
        const double decay = std::exp(-(air + bend + kPi * hz * kThermal) / sampleRate);
        const double cs = decay * std::cos(omega / sampleRate), sn = decay * std::sin(omega / sampleRate);
        // 変位 q = A cos(ωt)、出すのはその速さ
        double q = shape, p = 0;
        const double gain = -omega * heard;
        for (int n = start; n < end + fade && n < static_cast<int>(out.size()); ++n) {
            const double stop = n < end ? 1.0 : 1.0 - static_cast<double>(n - end) / fade;
            out[n] += static_cast<float>(gain * p * stop);
            const double next = cs * q - sn * p;
            p = sn * q + cs * p;
            q = next;
        }
    }
}

void applyPickupCircuit(std::vector<float>& signal, double sampleRate, double hz, double q) {
    const double w = 2 * kPi * hz / sampleRate, alpha = std::sin(w) / (2 * q), c = std::cos(w);
    const double a0 = 1 + alpha, b0 = (1 - c) / 2 / a0, b1 = (1 - c) / a0, a1 = -2 * c / a0, a2 = (1 - alpha) / a0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (float& v : signal) {
        const double y = b0 * v + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = v; y2 = y1; y1 = y;
        v = static_cast<float>(y);
    }
}

}  // namespace dropa
