#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dropa {

// サンプルの間まで含めた最大値(True Peak)を測る。4倍に細かくして調べる(ITU-R BS.1770 の考え方)。
// サンプルが 0dB 以下でも、間の波形が超えれば再生機器で割れることがある
class TruePeak {
public:
    void reset() {
        history_.fill(0.0f);
        at_ = 0;
    }

    // 1サンプル入れて、そのあたりの最大の大きさを返す(結果は数サンプル遅れる)
    float push(float sample) {
        // 同じ値を2か所に書き、いつも続きの kTaps 個として読めるようにする
        history_[at_] = history_[at_ + kTaps] = sample;
        at_ = (at_ + 1) % kTaps;
        const float* oldest = history_.data() + at_;
        float peak = 0.0f;
        for (const Phase& phase : table()) {
            float sum = 0.0f;
            for (std::size_t i = 0; i < kTaps; ++i) sum += phase[i] * oldest[i];
            peak = (std::max)(peak, std::abs(sum));  // windows.h の max マクロを避ける
        }
        return peak;
    }

private:
    static constexpr std::size_t kTaps = 12, kOver = 4;
    using Phase = std::array<float, kTaps>;

    // 窓を掛けた sinc 補間の係数。最初の1本はサンプルそのもの
    static const std::array<Phase, kOver>& table() {
        static const std::array<Phase, kOver> phases = [] {
            constexpr double pi = 3.141592653589793;
            std::array<Phase, kOver> result{};
            for (std::size_t p = 0; p < kOver; ++p) {
                double total = 0.0;
                for (std::size_t i = 0; i < kTaps; ++i) {
                    const double x = static_cast<double>(i) - 5.0 - static_cast<double>(p) / kOver;
                    const double sinc = x == 0.0 ? 1.0 : std::sin(pi * x) / (pi * x);
                    const double window = 0.5 + 0.5 * std::cos(pi * x / 7.0);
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
