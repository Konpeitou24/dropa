#pragma once
// 出ていく音の周波数ごとの大きさ。画面の側で計算する
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

#include "../common/Effect.h"

namespace dropa::fx::eq {

class Spectrum {
public:
    static constexpr int kSize = 4096;
    static constexpr float kFloor = -96.0f;

    Spectrum() { db_.fill(kFloor); }

    // 新しい音が来ていなければ、下がるだけ
    void update(const Scope& scope) {
        const unsigned count = scope.count();
        const bool moved = count != seen_ && count >= kSize;
        seen_ = count;
        std::vector<std::complex<float>> x(kSize);
        if (moved) {
            for (int i = 0; i < kSize; ++i) {
                const float window = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / kSize);
                x[i] = scope.at(count - kSize + static_cast<unsigned>(i)) * window;
            }
            transform(x);
        }
        for (int i = 0; i < kSize / 2; ++i) {
            // 正弦波の振幅 1 が 0dB になるように直す
            const float level = moved ? 20.0f * std::log10(std::abs(x[i]) * 4.0f / kSize + 1e-9f) : kFloor;
            db_[i] = (std::max)(level, db_[i] - 1.2f);
        }
    }

    // from〜to(Hz)の中で一番大きい所。狭い時は前後をつなぐ
    float level(double from, double to, double sampleRate) const {
        const double scale = kSize / sampleRate;
        const double a = from * scale, b = (std::min)(to * scale, kSize / 2 - 2.0);
        if (a >= b || a >= kSize / 2 - 2.0) return kFloor;
        if (b - a < 1.0) {
            const double mid = (a + b) / 2;
            const int i = static_cast<int>(mid);
            const float t = static_cast<float>(mid - i);
            return db_[i] * (1.0f - t) + db_[i + 1] * t;
        }
        float most = kFloor;
        for (int i = static_cast<int>(a); i <= static_cast<int>(b); ++i) most = (std::max)(most, db_[i]);
        return most;
    }

private:
    static void transform(std::vector<std::complex<float>>& x) {
        const int n = static_cast<int>(x.size());
        for (int i = 1, j = 0; i < n; ++i) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
            if (i < j) std::swap(x[i], x[j]);
        }
        for (int length = 2; length <= n; length <<= 1) {
            const float angle = -6.2831853f / static_cast<float>(length);
            const std::complex<float> step(std::cos(angle), std::sin(angle));
            for (int i = 0; i < n; i += length) {
                std::complex<float> w(1.0f, 0.0f);
                for (int k = 0; k < length / 2; ++k, w *= step) {
                    const std::complex<float> a = x[i + k], b = x[i + k + length / 2] * w;
                    x[i + k] = a + b;
                    x[i + k + length / 2] = a - b;
                }
            }
        }
    }

    std::array<float, kSize / 2> db_{};
    unsigned seen_ = 0;
};

}  // namespace dropa::fx::eq
