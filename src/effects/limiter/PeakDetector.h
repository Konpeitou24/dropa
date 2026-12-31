#pragma once
// サンプルの間の山を細かく探す。リミッター用に、メーターの TruePeak より長い補間(64点・8倍)を使う
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dropa {

class PeakDetector {
public:
    static constexpr int kDelay = 32;  // 結果が指すのは、これだけ前のサンプルから次のサンプルまで

    void reset() {
        history_.fill(0.0f);
        at_ = 0;
    }

    float push(float sample) {
        history_[at_] = history_[at_ + kTaps] = sample;
        at_ = (at_ + 1) % kTaps;
        const float* oldest = history_.data() + at_;
        float peak = 0.0f;
        for (const Phase& phase : table()) {
            float sum = 0.0f;
            for (std::size_t i = 0; i < kTaps; ++i) sum += phase[i] * oldest[i];
            peak = (std::max)(peak, std::abs(sum));
        }
        return peak;
    }

private:
    static constexpr std::size_t kTaps = 64, kOver = 8;
    using Phase = std::array<float, kTaps>;

    static const std::array<Phase, kOver>& table() {
        static const std::array<Phase, kOver> phases = [] {
            constexpr double pi = 3.141592653589793;
            std::array<Phase, kOver> result{};
            for (std::size_t p = 0; p < kOver; ++p) {
                double total = 0.0;
                for (std::size_t i = 0; i < kTaps; ++i) {
                    const double x = static_cast<double>(i) - (kTaps - 1 - kDelay) - static_cast<double>(p) / kOver;
                    const double sinc = x == 0.0 ? 1.0 : std::sin(pi * x) / (pi * x);
                    const double window = 0.5 + 0.5 * std::cos(pi * x / (kTaps / 2 + 1));
                    result[p][i] = static_cast<float>(sinc * window);
                    total += result[p][i];
                }
                for (float& value : result[p]) value = static_cast<float>(value / total);
            }
            return result;
        }();
        return phases;
    }

    std::array<float, kTaps * 2> history_{};
    std::size_t at_ = 0;
};

}  // namespace dropa
