#pragma once
// AUTO: 鳴っている音を数秒聞いて、ちょうどいい音量を決める。OS に依存しない
#include <algorithm>
#include <cmath>
#include <vector>

#include "../common/Effect.h"
#include "GainParams.h"

namespace dropa::fx::gain {

// 平均(RMS)を -18 dBFS に合わせる。ただし山は -6 dBFS を超えない
class AutoLevel {
public:
    static constexpr double kTargetDb = -18.0, kCeilingDb = -6.0;
    static constexpr std::size_t kFrames = 300;  // 10ms ごとの音で 3 秒ぶん

    // 音の入っていない所は数えない。聞き終えたら true
    bool add(const Frame& frame) {
        if (!done() && frame.in > 0.001f) {  // -60 dBFS
            powers_.push_back(frame.power);
            peak_ = (std::max)(peak_, frame.in);
        }
        return done();
    }
    bool done() const { return powers_.size() >= kFrames; }
    float progress() const { return static_cast<float>(powers_.size()) / kFrames; }

    // つまみの値。done() の後で呼ぶ
    double value() const {
        const auto mean = [this](double over) {
            double sum = 0.0;
            std::size_t n = 0;
            for (const float p : powers_) {
                if (p >= over) sum += p, ++n;
            }
            return n ? sum / n : 0.0;
        };
        const double loud = mean(mean(0.0) * 0.1);  // 余韻など、ずっと小さい所は平均に入れない
        const double db = (std::min)(kTargetDb - 10.0 * std::log10((std::max)(loud, 1e-12)), kCeilingDb - 20.0 * std::log10(peak_));
        const double rounded = std::round((std::max)(-kRange, (std::min)(kRange, db)) * 10.0) / 10.0;
        return gainValue(rounded);
    }

private:
    std::vector<float> powers_;
    float peak_ = 0.0f;
};

}  // namespace dropa::fx::gain
