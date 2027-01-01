#pragma once
// 出ていく音が天井をちょっとでも超えたかを調べる。TP の時はサンプルの間の山まで見る
#include <algorithm>
#include <cmath>
#include <vector>

#include "PeakDetector.h"

namespace dropa::fx::limiter {

class OverCheck {
public:
    // latency は処理の遅れ。天井を下げた直後の音は、下げる前の天井と比べる
    void prepare(int latency) { past_.assign(static_cast<std::size_t>(latency + PeakDetector::kDelay + 1), 0.0f); }

    void reset() {
        for (auto& peak : peaks_) peak.reset();
        std::fill(past_.begin(), past_.end(), 0.0f);
        at_ = 0;
    }

    bool push(const float* frame, int channels, float ceiling, bool truePeak) {
        const float before = past_[at_];
        past_[at_] = ceiling;
        at_ = (at_ + 1) % past_.size();
        const float limit = (std::max)(before, ceiling) * 1.00001f;  // 計算の丸めの分だけ見逃す
        bool over = false;
        for (int c = 0; c < channels; ++c) {
            const float between = peaks_[c].push(frame[c], truePeak);
            over |= std::abs(frame[c]) > limit || between > limit;
        }
        return over;
    }

private:
    PeakDetector peaks_[2];
    std::vector<float> past_{0.0f};
    std::size_t at_ = 0;
};

}  // namespace dropa::fx::limiter
