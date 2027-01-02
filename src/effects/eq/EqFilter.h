#pragma once
// 1バンド分のフィルター(状態変数型)。動かしながらでも暴れない。遅れは無い。
// 画面の線も同じ係数から計算するので、見た目と音がずれない
#include <algorithm>
#include <cmath>
#include <complex>

#include "EqParams.h"

namespace dropa::fx::eq {

struct Coefficients {
    double g = 0.0, k = 1.0, m0 = 1.0, m1 = 0.0, m2 = 0.0;
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
};

inline Coefficients design(int type, double hz, double db, double q, double sampleRate) {
    constexpr double pi = 3.141592653589793;
    Coefficients c;
    const double a = std::pow(10.0, db / 40.0);
    c.g = std::tan(pi * (std::min)(hz, sampleRate * 0.49) / sampleRate);
    c.k = 1.0 / q;
    switch (type) {
        case kBell: c.k = 1.0 / (q * a); c.m1 = c.k * (a * a - 1.0); break;
        case kLowShelf: c.g /= std::sqrt(a); c.m1 = c.k * (a - 1.0); c.m2 = a * a - 1.0; break;
        case kHighShelf: c.g *= std::sqrt(a); c.m0 = a * a; c.m1 = c.k * (1.0 - a) * a; c.m2 = 1.0 - a * a; break;
        case kLowCut: c.m1 = -c.k; c.m2 = -1.0; break;
        case kHighCut: c.m0 = 0.0; c.m2 = 1.0; break;
        default: c.m1 = -c.k; break;  // ノッチ
    }
    c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
    c.a2 = c.g * c.a1;
    c.a3 = c.g * c.a2;
    return c;
}

struct State {
    double ic1 = 0.0, ic2 = 0.0;
    double run(const Coefficients& c, double x) {
        const double v3 = x - ic2, v1 = c.a1 * ic1 + c.a2 * v3, v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        const double y = c.m0 * x + c.m1 * v1 + c.m2 * v2;
        if (!std::isfinite(y)) {
            ic1 = ic2 = 0.0;
            return 0.0;
        }
        return y;
    }
};

// その周波数での大きさ(倍率)
inline double magnitude(const Coefficients& c, double hz, double sampleRate) {
    constexpr double pi = 3.141592653589793;
    const std::complex<double> s(0.0, std::tan(pi * (std::min)(hz, sampleRate * 0.4999) / sampleRate) / c.g);
    return std::abs(c.m0 + (c.m1 * s + c.m2) / (s * s + c.k * s + 1.0));
}

}  // namespace dropa::fx::eq
