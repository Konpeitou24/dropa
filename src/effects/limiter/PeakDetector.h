#pragma once
// サンプルの間の山を細かく探す。リミッター用に、メーターの TruePeak より長い補間(64点・8倍)を使う
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define DROPA_PEAK_SSE 1
#endif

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
        // 位相 0 はサンプルそのものなので、計算しない
        float peak = std::abs(oldest[kTaps - 1 - kDelay]);
        const auto& phases = table();
        for (std::size_t p = 1; p < kOver; ++p) peak = (std::max)(peak, std::abs(dot(phases[p].data(), oldest)));
        return peak;
    }

private:
    static constexpr std::size_t kTaps = 64, kOver = 8;
    using Phase = std::array<float, kTaps>;

    // 4個ずつまとめて掛け算する(64点は4の倍数)
    static float dot(const float* a, const float* b) {
#ifdef DROPA_PEAK_SSE
        __m128 sum = _mm_setzero_ps(), other = _mm_setzero_ps();
        for (std::size_t i = 0; i < kTaps; i += 8) {
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)));
            other = _mm_add_ps(other, _mm_mul_ps(_mm_loadu_ps(a + i + 4), _mm_loadu_ps(b + i + 4)));
        }
        sum = _mm_add_ps(sum, other);
        sum = _mm_add_ps(sum, _mm_movehl_ps(sum, sum));
        return _mm_cvtss_f32(_mm_add_ss(sum, _mm_shuffle_ps(sum, sum, 1)));
#else
        float sum = 0.0f;
        for (std::size_t i = 0; i < kTaps; ++i) sum += a[i] * b[i];
        return sum;
#endif
    }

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
