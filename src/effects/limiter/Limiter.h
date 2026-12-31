#pragma once
// ブリックウォールリミッター。少し先を読んで、天井を超える前に滑らかに音量を下げる。
//   1. 入力(ゲイン後)の大きさから、要る下げ幅を出す
//   2. 先読みの長さの間の一番深い下げを保ち、戻りだけ Release でゆっくりにする
//   3. 同じ長さで平均して角を取る。音はその分だけ遅らせるので、天井を超えない
#include <algorithm>
#include <cmath>
#include <vector>

#include "../../core/TruePeak.h"

namespace dropa {

class Limiter {
public:
    static constexpr int kDetectorDelay = 6;  // TruePeak の結果が遅れるサンプル数

    void prepare(double sampleRate) {
        rate_ = sampleRate;
        window_ = (std::max)(8, static_cast<int>(std::lround(sampleRate * 0.003)));
        for (auto& line : delay_) line.assign(static_cast<std::size_t>(window_ - 1 + kDetectorDelay + 1), 0.0f);
        holdValue_.assign(static_cast<std::size_t>(window_), 1.0f);
        holdTime_.assign(static_cast<std::size_t>(window_), 0);
        average_.assign(static_cast<std::size_t>(window_), 1.0f);
        reset();
    }

    void reset() {
        for (auto& line : delay_) std::fill(line.begin(), line.end(), 0.0f);
        std::fill(average_.begin(), average_.end(), 1.0f);
        for (auto& peak : truePeak_) peak.reset();
        head_ = size_ = averageAt_ = delayAt_ = 0;
        time_ = 0;
        sum_ = static_cast<double>(window_);
        envelope_ = 1.0f;
        last_ = 0.0f;
    }

    int latency() const { return window_ - 1 + kDetectorDelay; }

    // frame は channels 個の1サンプル(入力を入れると、遅れた出力に置き換わる)。戻り値は掛けた倍率
    float process(float* frame, int channels, float ceiling, double releaseMs, bool useTruePeak, bool bypass) {
        float peak = 0.0f, between = 0.0f;
        for (int c = 0; c < channels; ++c) {
            if (!std::isfinite(frame[c])) frame[c] = 0.0f;
            between = (std::max)(between, truePeak_[c].push(frame[c]));
        }
        const int size = static_cast<int>(delay_[0].size());
        for (int c = 0; c < channels; ++c) delay_[c][delayAt_] = frame[c];
        // 大きさを測るのは、検出の遅れに合わせた少し前のサンプル
        const int measured = (delayAt_ + size - kDetectorDelay) % size;
        for (int c = 0; c < channels; ++c) peak = (std::max)(peak, std::abs(delay_[c][measured]));
        if (useTruePeak) peak = (std::max)({peak, between, last_});  // 両隣との間の山も見る
        last_ = between;

        const float needed = peak > ceiling ? ceiling / peak : 1.0f;
        const float held = hold(needed);
        const float release = static_cast<float>(1.0 - std::exp(-1.0 / ((std::max)(1.0, releaseMs) * 0.001 * rate_)));
        envelope_ = held < envelope_ ? held : envelope_ + (held - envelope_) * release;
        sum_ += static_cast<double>(envelope_) - average_[averageAt_];
        average_[averageAt_] = envelope_;
        if (++averageAt_ == window_) {
            averageAt_ = 0;
            sum_ = 0.0;  // 足し引きの誤差をためない
            for (float v : average_) sum_ += v;
        }
        const float gain = (std::min)(1.0f, static_cast<float>(sum_ / window_));

        const int oldest = (delayAt_ + 1) % size;
        for (int c = 0; c < channels; ++c) {
            const float x = delay_[c][oldest];
            // 最後の丸めは、計算の誤差で天井をわずかに超えるのを止めるだけ
            frame[c] = bypass ? x : (std::max)(-ceiling, (std::min)(ceiling, x * gain));
        }
        delayAt_ = oldest;
        ++time_;
        return bypass ? 1.0f : gain;
    }

private:
    // 直近 window_ サンプルの最小値。小さくなる順の列を持つ
    float hold(float value) {
        while (size_ > 0 && holdValue_[(head_ + size_ - 1) % window_] >= value) --size_;
        if (size_ > 0 && holdTime_[head_] <= time_ - window_) {
            head_ = (head_ + 1) % window_;
            --size_;
        }
        const int at = (head_ + size_) % window_;
        holdValue_[at] = value;
        holdTime_[at] = time_;
        ++size_;
        return holdValue_[head_];
    }

    double rate_ = 48000.0, sum_ = 0.0;
    int window_ = 8, head_ = 0, size_ = 0, averageAt_ = 0, delayAt_ = 0;
    long long time_ = 0;
    float envelope_ = 1.0f, last_ = 0.0f;
    std::vector<float> delay_[2], holdValue_, average_;
    std::vector<long long> holdTime_;
    TruePeak truePeak_[2];
};

}  // namespace dropa
