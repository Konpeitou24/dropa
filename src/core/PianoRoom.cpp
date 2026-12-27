// 部屋と2本のマイク
#include <cmath>

#include "Piano.h"

namespace dropa {
constexpr float kRoomLevel = 0.22f;

// 最初の反射の後ろに、8本の遅延を混ぜ合わせた長い響きが続く
void Piano::room(float* left, float* right, int frames) noexcept {
    constexpr float kGainAt[4] = {0.22f, -0.17f, 0.13f, -0.10f};
    for (int i = 0; i < frames; ++i) {
        early_[earlyCursor_] = left[i];
        earlyR_[earlyCursor_] = right[i];
        float nearLeft = 0.0f, nearRight = 0.0f;
        for (int t = 0; t < 4; ++t) {
            nearLeft += kGainAt[t] * early_[(earlyCursor_ + kEarly - tapAt_[0][t]) % kEarly];
            nearRight += kGainAt[t] * earlyR_[(earlyCursor_ + kEarly - tapAt_[1][t]) % kEarly];
        }
        earlyCursor_ = (earlyCursor_ + 1) % kEarly;

        float out[kLines];
        float sum = 0.0f;
        for (int k = 0; k < kLines; ++k) {
            const float x = lines_[k][(cursor_ + kLineSize - length_[k]) % kLineSize];
            damped_[k] += 0.55f * (x - damped_[k]);  // 高い音ほど壁に吸われる
            out[k] = damped_[k];
            sum += out[k];
        }
        const float in = (nearLeft + nearRight) * 0.5f;
        for (int k = 0; k < kLines; ++k) {
            const float x = in + (out[k] - sum * (2.0f / kLines)) * feedback_[k];
            lines_[k][cursor_] = std::abs(x) < 1e-18f ? 0.0f : x;
        }
        cursor_ = (cursor_ + 1) % kLineSize;
        left[i] = left[i] * 0.8f + nearLeft * 0.7f + kRoomLevel * (out[0] - out[2] + out[4] - out[6]);
        right[i] = right[i] * 0.8f + nearRight * 0.7f + kRoomLevel * (out[1] - out[3] + out[5] - out[7]);
    }
}

}  // namespace dropa
