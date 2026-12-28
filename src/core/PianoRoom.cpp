// 部屋と2本のマイク
#include <algorithm>
#include <cmath>

#include "Piano.h"

namespace dropa {
constexpr float kRoomLevel = 0.12f;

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
        left[i] = left[i] * 1.0f + nearLeft * 0.3f + kRoomLevel * (out[0] - out[2] + out[4] - out[6]);
        right[i] = right[i] * 1.0f + nearRight * 0.3f + kRoomLevel * (out[1] - out[3] + out[5] - out[7]);
    }
}

// 響板の共鳴は飛び飛びなので、そのままだと倍音が高さしだいで 20dB も上下し、鍵ごとに音色が変わる
void Piano::measureBoard() {
    constexpr int kWide = kEven / 20;  // ならす幅(およそ半オクターブ)
    std::array<float, kEven> raw{};
    for (int i = 0; i < kEven; ++i) raw[i] = static_cast<float>(boardGain(20.0 * std::pow(1000.0, i / (kEven - 1.0))));
    for (int i = 0; i < kEven; ++i) {
        const int from = (std::max)(0, i - kWide), to = (std::min)(kEven - 1, i + kWide);
        double sum = 0.0;
        for (int j = from; j <= to; ++j) sum += std::log((std::max)(raw[j], 1e-6f));
        even_[i] = static_cast<float>(std::clamp(std::exp(sum / (to - from + 1)) / (std::max)(raw[i], 1e-6f), 0.1, 8.0));
    }
}

void Piano::evenOut(Voice& v, double from, int pitch) const {
    constexpr double kPi = 3.14159265358979323846;
    const double low = std::clamp((60 - pitch) / 12.0, 0.0, 1.0);
    for (int k = 0; k < v.count; ++k) {
        if (v.gain[k] == 0.0f) continue;
        const double hz = std::atan2(v.sin[k], v.cos[k]) * rate_ / (2.0 * kPi);
        // 低い鍵は柔らかいハンマーにする。700Hz より上が残りすぎると、チェンバロのように聞こえる
        v.gain[k] *= static_cast<float>(std::pow(1.0 + std::pow(hz / 700.0, 2.0), -0.5 * low));
        if (hz < from) continue;
        const double at = std::log((std::max)(hz, 20.0) / 20.0) / std::log(1000.0) * (kEven - 1);
        v.gain[k] *= even_[static_cast<int>(std::clamp(at, 0.0, kEven - 1.0) + 0.5)];
    }
}

}  // namespace dropa
