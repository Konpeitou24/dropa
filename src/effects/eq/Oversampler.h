#pragma once
// 2倍ずつの変換を重ねる。全域通過フィルター2本の半帯域型で、大きさは平らなまま遅れはほぼ無い
#include <cmath>

namespace dropa::fx::eq {

constexpr int kStages = 3;  // 8倍まで

class HalfBand {
public:
    static constexpr int kMax = 8;

    // count 個の係数を作る。transition は切り替わりの幅(高い方の周波数に対する比)
    void design(int count, double transition) {
        constexpr double pi = 3.141592653589793;
        count_ = count;
        double k = std::tan((1.0 - transition * 2.0) * pi / 4.0);
        k *= k;
        const double root = std::pow(1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = count * 2 + 1;
        for (int n = 0; n < count; ++n) {
            double num = 0.0, den = 0.5;
            for (int i = 0, sign = 1; i < 8; ++i, sign = -sign)
                num += std::pow(q, i * (i + 1)) * std::sin((2 * i + 1) * (n + 1) * pi / order) * sign;
            for (int i = 1, sign = -1; i < 8; ++i, sign = -sign)
                den += std::pow(q, i * i) * std::cos(2 * i * (n + 1) * pi / order) * sign;
            const double w = num * std::pow(q, 0.25) / den, ww = w * w;
            const double x = std::sqrt((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            a_[n] = (1.0 - x) / (1.0 + x);
        }
        reset();
    }
    void reset() {
        for (int i = 0; i < kMax; ++i) x_[i] = y_[i] = 0.0;
    }
    void up(double in, double& first, double& second) {
        first = path(0, in);
        second = path(1, in);
    }
    double down(double first, double second) { return 0.5 * (path(0, second) + path(1, first)); }

private:
    double path(int from, double v) {
        for (int i = from; i < count_; i += 2) {
            const double y = a_[i] * (v - y_[i]) + x_[i];
            x_[i] = v;
            y_[i] = y;
            v = y;
        }
        return v;
    }
    double a_[kMax] = {}, x_[kMax] = {}, y_[kMax] = {};
    int count_ = 0;
};

// 1チャンネル分の上げ下げ
struct Oversampler {
    HalfBand rise[kStages], fall[kStages];
    Oversampler() {
        for (int s = 0; s < kStages; ++s) {
            // 1段目だけ鋭くする。上の段は余裕がある
            rise[s].design(s == 0 ? 8 : 4, s == 0 ? 0.04 : s == 1 ? 0.2 : 0.35);
            fall[s] = rise[s];
        }
    }
    void reset() {
        for (int s = 0; s < kStages; ++s) {
            rise[s].reset();
            fall[s].reset();
        }
    }
    // in を 2^stages 個に増やす。out は 8 個分
    void up(double in, int stages, double* out) {
        out[0] = in;
        for (int s = 0; s < stages; ++s) {
            double next[8];
            for (int i = 0; i < (1 << s); ++i) rise[s].up(out[i], next[2 * i], next[2 * i + 1]);
            for (int i = 0; i < (2 << s); ++i) out[i] = next[i];
        }
    }
    double down(double* v, int stages) {
        for (int s = stages - 1; s >= 0; --s)
            for (int i = 0; i < (1 << s); ++i) v[i] = fall[s].down(v[2 * i], v[2 * i + 1]);
        return v[0];
    }
};

}  // namespace dropa::fx::eq
