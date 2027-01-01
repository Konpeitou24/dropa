#pragma once
// ブリックウォールリミッター。少し先を読んで、天井を超える前に滑らかに音量を下げる。
//   1. 入力(ゲイン後)の大きさから、要る下げ幅を出す
//   2. 先読みより少し長い間の一番深い下げを保ち、戻りだけ Release でゆっくりにする
//   3. 同じ長さで平均して角を取る。音はその分だけ遅らせるので、天井を超えない
#include <algorithm>
#include <cmath>
#include <vector>

#include "PeakDetector.h"

namespace dropa {

class Limiter {
public:
    static constexpr int kDetectorDelay = PeakDetector::kDelay;

    void prepare(double sampleRate, double lookaheadSeconds = 0.003) {
        rate_ = sampleRate;
        window_ = (std::max)(8, static_cast<int>(std::lround(sampleRate * lookaheadSeconds)));
        // 低い音の山と山の間で音量が戻ると波の形が崩れるので、下げは 12.5ms 長く保つ(遅れは増えない)
        span_ = window_ + static_cast<int>(std::lround(sampleRate * 0.0125));
        for (auto& line : delay_) line.assign(static_cast<std::size_t>(window_ - 1 + kDetectorDelay + 1), 0.0f);
        holdValue_.assign(static_cast<std::size_t>(span_), 1.0f);
        holdTime_.assign(static_cast<std::size_t>(span_), 0);
        average_.assign(static_cast<std::size_t>(window_), 1.0f);
        slowDown_ = step(400.0);
        slowUp_ = step(1200.0);
        fastMs_ = -1.0;
        reset();
    }

    void reset() {
        for (auto& line : delay_) std::fill(line.begin(), line.end(), 0.0f);
        std::fill(average_.begin(), average_.end(), 1.0f);
        for (auto& peak : truePeak_) peak.reset();
        head_ = size_ = averageAt_ = delayAt_ = 0;
        time_ = 0;
        sum_ = static_cast<double>(window_);
        envelope_ = slow_ = 1.0f;
        last_ = 0.0f;
    }

    int latency() const { return window_ - 1 + kDetectorDelay; }

    // frame は channels 個の1サンプル(入力を入れると、遅れた出力に置き換わる)。戻り値は掛けた倍率
    float process(float* frame, int channels, float ceiling, double releaseMs, bool useTruePeak, bool bypass, bool autoRelease = false) {
        float peak = 0.0f, between = 0.0f;
        for (int c = 0; c < channels; ++c) {
            if (!std::isfinite(frame[c])) frame[c] = 0.0f;
            between = (std::max)(between, truePeak_[c].push(frame[c], useTruePeak));
        }
        const int size = static_cast<int>(delay_[0].size());
        for (int c = 0; c < channels; ++c) delay_[c][delayAt_] = frame[c];
        // 大きさを測るのは、検出の遅れに合わせた少し前のサンプル
        const int measured = delayAt_ >= kDetectorDelay ? delayAt_ - kDetectorDelay : delayAt_ + size - kDetectorDelay;
        for (int c = 0; c < channels; ++c) peak = (std::max)(peak, std::abs(delay_[c][measured]));
        if (useTruePeak) peak = (std::max)({peak, between, last_});  // 両隣との間の山も見る
        last_ = between;

        const float gain = follow(peak, ceiling, releaseMs, autoRelease);

        const int oldest = delayAt_ + 1 == size ? 0 : delayAt_ + 1;
        for (int c = 0; c < channels; ++c) {
            const float x = delay_[c][oldest];
            // 最後の丸めは、計算の誤差で天井をわずかに超えるのを止めるだけ
            frame[c] = bypass ? x : (std::max)(-ceiling, (std::min)(ceiling, x * gain));
        }
        delayAt_ = oldest;
        return bypass ? 1.0f : gain;
    }

    int window() const { return window_; }

    // 大きさ peak が来た時の、掛ける倍率を進める。peak が出てくるのを window() - 1 個遅らせて掛けると天井を超えない
    float follow(float peak, float ceiling, double releaseMs, bool autoRelease) {
        const float needed = peak > ceiling ? ceiling / peak : 1.0f;
        const float held = hold(needed);
        // 自動: 速い戻り(60ms)と、下げが続いた時だけ効くゆっくりした戻りの、深い方を使う
        const double fast = autoRelease ? 60.0 : releaseMs;
        if (fast != fastMs_) {  // 割合の計算は重いので、時間が変わった時だけ
            fastMs_ = fast;
            fast_ = step(fast);
        }
        envelope_ = held < envelope_ ? held : envelope_ + (held - envelope_) * fast_;
        slow_ += (held - slow_) * (held < slow_ ? slowDown_ : slowUp_);
        const float level = autoRelease ? (std::min)(envelope_, slow_) : envelope_;
        sum_ += static_cast<double>(level) - average_[averageAt_];
        average_[averageAt_] = level;
        if (++averageAt_ == window_) {
            averageAt_ = 0;
            sum_ = 0.0;  // 足し引きの誤差をためない
            for (float v : average_) sum_ += v;
        }
        ++time_;
        return (std::min)(1.0f, static_cast<float>(sum_ / window_));
    }

private:
    // この時間で目標に近づく時の、1サンプルあたりの割合
    float step(double ms) const { return static_cast<float>(1.0 - std::exp(-1.0 / ((std::max)(1.0, ms) * 0.001 * rate_))); }

    // 直近 span_ サンプルの最小値。小さくなる順の列を持つ
    float hold(float value) {
        const auto wrap = [this](int index) { return index >= span_ ? index - span_ : index; };  // 割り算は重い
        while (size_ > 0 && holdValue_[wrap(head_ + size_ - 1)] >= value) --size_;
        if (size_ > 0 && holdTime_[head_] <= time_ - span_) {
            head_ = wrap(head_ + 1);
            --size_;
        }
        const int at = wrap(head_ + size_);
        holdValue_[at] = value;
        holdTime_[at] = time_;
        ++size_;
        return holdValue_[head_];
    }

    double rate_ = 48000.0, sum_ = 0.0;
    int window_ = 8, span_ = 8, head_ = 0, size_ = 0, averageAt_ = 0, delayAt_ = 0;
    long long time_ = 0;
    float envelope_ = 1.0f, slow_ = 1.0f, last_ = 0.0f, fast_ = 0.0f, slowDown_ = 0.0f, slowUp_ = 0.0f;
    double fastMs_ = -1.0;
    std::vector<float> delay_[2], holdValue_, average_;
    std::vector<long long> holdTime_;
    PeakDetector truePeak_[2];
};

}  // namespace dropa
