#pragma once
// 音の点の数を factor 倍に増やす・元に戻すための直線位相フィルター(行きと帰りで kDelay ずつ遅れる)
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "PeakDetector.h"

namespace dropa {

class Oversampler {
public:
    static constexpr int kTaps = 64;           // 元の1サンプルあたりの長さ
    static constexpr int kDelay = kTaps / 2;  // 片道の遅れ(元のサンプル数)

    void prepare(int factor) {
        factor_ = factor;
        const int length = factor * kTaps + 1, middle = factor * kDelay;
        constexpr double pi = 3.141592653589793;
        std::vector<double> h(static_cast<std::size_t>(length));
        double total = 0.0;
        for (int i = 0; i < length; ++i) {
            const double x = static_cast<double>(i - middle) / factor, r = static_cast<double>(i - middle) / (middle + 1);
            const double sinc = x == 0.0 ? 1.0 : std::sin(pi * x) / (pi * x);
            h[i] = sinc * PeakDetector::bessel(8.0 * std::sqrt((std::max)(0.0, 1.0 - r * r))) / PeakDetector::bessel(8.0);
            total += h[i];
        }
        down_.assign(static_cast<std::size_t>(length + 7) / 8 * 8, 0.0f);
        const std::size_t head = down_.size() - static_cast<std::size_t>(length);  // 余りは古い側に置く(遅れが増えないように)
        for (int i = 0; i < length; ++i) down_[head + i] = static_cast<float>(h[i] / total);
        // 増やす側は、位相ごとに分けて持つ(長さは 8 の倍数にそろえる)
        up_.assign(static_cast<std::size_t>(factor) * kUp, 0.0f);
        for (int i = 0; i < length; ++i)
            up_[static_cast<std::size_t>(i % factor) * kUp + (kUp - 1 - static_cast<std::size_t>(i / factor))] =
                static_cast<float>(h[i] / total * factor);
        low_.assign(kUp * 2, 0.0f);
        high_.assign(down_.size() * 2, 0.0f);
        reset();
    }

    void reset() {
        std::fill(low_.begin(), low_.end(), 0.0f);
        std::fill(high_.begin(), high_.end(), 0.0f);
        lowAt_ = highAt_ = 0;
    }

    // 1サンプルを factor 個にする
    void up(float sample, float* out) {
        low_[lowAt_] = low_[lowAt_ + kUp] = sample;
        lowAt_ = (lowAt_ + 1) % kUp;
        for (int p = 0; p < factor_; ++p) out[p] = PeakDetector::dot(up_.data() + static_cast<std::size_t>(p) * kUp, low_.data() + lowAt_, kUp);
    }

    // factor 個を1サンプルに戻す。最初の点の位置の値を返す
    float down(const float* in) {
        const std::size_t size = down_.size();
        float result = 0.0f;
        for (int p = 0; p < factor_; ++p) {
            high_[highAt_] = high_[highAt_ + size] = in[p];
            highAt_ = (highAt_ + 1) % size;
            if (p == 0) result = PeakDetector::dot(down_.data(), high_.data() + highAt_, size);  // 左右対称なので向きは問わない
        }
        return result;
    }

private:
    static constexpr std::size_t kUp = kTaps + 8;  // kTaps + 1 を 8 の倍数に
    int factor_ = 1;
    std::size_t lowAt_ = 0, highAt_ = 0;
    std::vector<float> up_, down_, low_, high_;
};

}  // namespace dropa
