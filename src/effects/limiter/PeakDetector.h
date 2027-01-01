#pragma once
// サンプルの間の山を細かく探す。リミッター用に、メーターの TruePeak より長い補間(128点・8倍)を使う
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
    static constexpr int kDelay = 64;  // 結果が指すのは、これだけ前のサンプルから次のサンプルまで

    void reset() {
        history_.fill(0.0f);
        at_ = 0;
    }

    // measure が false の時は、音を覚えるだけ(サンプルの間を見ない時の計算を省く)
    float push(float sample, bool measure = true) {
        history_[at_] = history_[at_ + kTaps] = sample;
        at_ = (at_ + 1) % kTaps;
        if (!measure) return 0.0f;
        const float* oldest = history_.data() + at_;
        // 位相 0 はサンプルそのものなので、計算しない
        float peak = std::abs(oldest[kTaps - 1 - kDelay]);
        const auto& phases = table();
        for (std::size_t p = 1; p < kOver; ++p) peak = (std::max)(peak, std::abs(dot(phases[p].data(), oldest, kTaps)));
        return peak;
    }

    // 4個ずつ2組まとめて掛け算して足す(count は 8 の倍数)
    static float dot(const float* a, const float* b, std::size_t count) {
#ifdef DROPA_PEAK_SSE
        __m128 sum = _mm_setzero_ps(), other = _mm_setzero_ps();
        for (std::size_t i = 0; i < count; i += 8) {
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)));
            other = _mm_add_ps(other, _mm_mul_ps(_mm_loadu_ps(a + i + 4), _mm_loadu_ps(b + i + 4)));
        }
        sum = _mm_add_ps(sum, other);
        sum = _mm_add_ps(sum, _mm_movehl_ps(sum, sum));
        return _mm_cvtss_f32(_mm_add_ss(sum, _mm_shuffle_ps(sum, sum, 1)));
#else
        float sum = 0.0f;
        for (std::size_t i = 0; i < count; ++i) sum += a[i] * b[i];
        return sum;
#endif
    }

    // 変形ベッセル関数 I0(Kaiser 窓の形)
    static double bessel(double x) {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 32; ++k) {
            term *= (x / 2.0 / k) * (x / 2.0 / k);
            sum += term;
        }
        return sum;
    }

private:
    static constexpr std::size_t kTaps = 128, kOver = 8;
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
                    // 窓は弱めの Kaiser。高い音の山を低く見積もると天井を超えるので、高域まで測れる形にする
                    const double r = x / (kTaps / 2 + 1);
                    const double window = bessel(std::sqrt((std::max)(0.0, 1.0 - r * r))) / bessel(1.0);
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
