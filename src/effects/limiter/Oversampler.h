#pragma once
// 音の点の数を2倍に増やす・元に戻すための直線位相フィルター。32倍は、これを5段重ねる。
// 係数の半分が 0 になる形(ハーフバンド)なので、計算するのは残りの半分だけでよい
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "PeakDetector.h"

namespace dropa {

class Oversampler {
public:
    // taps は掛け算する係数の数(8 の倍数)。片道の遅れは、少ない側で taps / 2 サンプル
    void prepare(int taps) {
        taps_ = static_cast<std::size_t>(taps);
        constexpr double pi = 3.141592653589793;
        coefficients_.assign(taps_, 0.0f);
        std::vector<double> h(taps_);
        double total = 0.0;
        for (std::size_t k = 0; k < taps_; ++k) {
            const double from = 2.0 * k + 1.0 - taps, x = from / 2.0, r = from / (taps + 1);
            h[k] = std::sin(pi * x) / (pi * x) * PeakDetector::bessel(8.0 * std::sqrt((std::max)(0.0, 1.0 - r * r))) /
                   PeakDetector::bessel(8.0);
            total += h[k];
        }
        for (std::size_t k = 0; k < taps_; ++k) coefficients_[k] = static_cast<float>(h[k] / total);
        for (Line* line : {&low_, &odd_, &even_}) line->values.assign(taps_ * 2, 0.0f);
        reset();
    }

    void reset() {
        for (Line* line : {&low_, &odd_, &even_}) {
            std::fill(line->values.begin(), line->values.end(), 0.0f);
            line->at = 0;
        }
    }

    // 1サンプルを2個にする。片方は元の値そのもの
    void up(float sample, float* out) {
        low_.push(sample, taps_);
        const float* oldest = low_.values.data() + low_.at;
        out[0] = oldest[taps_ / 2 - 1];
        out[1] = PeakDetector::dot(coefficients_.data(), oldest, taps_);
    }

    // 2個を1サンプルに戻す。最初の点の位置の値を返す
    float down(const float* in) {
        even_.push(in[0], taps_);
        const float result = 0.5f * (even_.values[even_.at + taps_ / 2 - 1] +
                                     PeakDetector::dot(coefficients_.data(), odd_.values.data() + odd_.at, taps_));
        odd_.push(in[1], taps_);
        return result;
    }

private:
    // 直近 length 個を、いつも続いた場所で読める輪(values + at が一番古い)
    struct Line {
        void push(float value, std::size_t length) {
            values[at] = values[at + length] = value;
            if (++at == length) at = 0;
        }
        std::vector<float> values;
        std::size_t at = 0;
    };

    std::size_t taps_ = 8;
    std::vector<float> coefficients_;
    Line low_, odd_, even_;
};

}  // namespace dropa
