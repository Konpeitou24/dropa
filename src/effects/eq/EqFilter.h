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

// カットは2次の段を重ねる。ほかの形は1段
constexpr int kSections = 5;
struct Chain {
    int count = 1;
    Coefficients s[kSections];
};

inline Chain chain(int type, int slope, double hz, double db, double q, double sampleRate) {
    Chain out;
    if (!isCut(type) || slope == kAnalog) {
        out.s[0] = design(type, hz, db, q, sampleRate);
        return out;
    }
    constexpr double pi = 3.141592653589793;
    const bool low = type == kLowCut;
    const double g = std::tan(pi * (std::min)(hz, sampleRate * 0.49) / sampleRate);
    // 直角のカット: 10次の楕円フィルター(通す側の波打ち 0.1dB、切る側 -60dB)。{極の周波数, 1/Q, 零点との比の2乗}
    static constexpr double brick[kSections][3] = {
        {0.496005742707, 1.634099522945, 0.013069427116}, {0.748904449747, 0.664766349915, 0.203317489416},
        {0.911135027442, 0.250904732404, 0.545377828766}, {0.982027215360, 0.090650402401, 0.786348409960},
        {1.006808763848, 0.022565807018, 0.887679558197}};
    const int order = slope == kDb12 ? 2 : slope == kDb24 ? 4 : slope == kDb48 ? 8 : 10;
    out.count = order / 2;
    for (int i = 0; i < out.count; ++i) {
        Coefficients& c = out.s[i];
        double r = 0.0;
        if (slope == kBrick) {
            c.g = low ? g / brick[i][0] : g * brick[i][0];
            c.k = brick[i][1];
            r = brick[i][2];
        } else {
            c.g = g;
            c.k = 2.0 * std::sin((2 * i + 1) * pi / (2 * order));
        }
        // 低い方を切る: (s² + r) / (s² + ks + 1)。高い方を切る: (r s² + 1) / (s² + ks + 1)
        c.m0 = low ? 1.0 : r;
        c.m1 = low ? -c.k : -c.k * r;
        c.m2 = low ? r - 1.0 : 1.0 - r;
        if (slope == kBrick && i == 0) {  // 偶数次の分の音量合わせ
            const double gain = std::pow(10.0, -0.1 / 20.0);
            c.m0 *= gain;
            c.m1 *= gain;
            c.m2 *= gain;
        }
        c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
        c.a2 = c.g * c.a1;
        c.a3 = c.g * c.a2;
    }
    return out;
}

// その周波数での大きさ(倍率)
inline double magnitude(const Coefficients& c, double hz, double sampleRate) {
    constexpr double pi = 3.141592653589793;
    const std::complex<double> s(0.0, std::tan(pi * (std::min)(hz, sampleRate * 0.4999) / sampleRate) / c.g);
    return std::abs(c.m0 + (c.m1 * s + c.m2) / (s * s + c.k * s + 1.0));
}

inline double magnitude(const Chain& c, double hz, double sampleRate) {
    double out = 1.0;
    for (int i = 0; i < c.count; ++i) out *= magnitude(c.s[i], hz, sampleRate);
    return out;
}

}  // namespace dropa::fx::eq
