#pragma once
// オーバーサンプリングの切り替え。倍率 1 は Brickwall そのまま。
// 2 倍以上は、点を増やした所で音量を下げ、元に戻した後に 2段目が天井からのはみ出しを抑える。
// どの倍率でも遅れは同じなので、切り替えてもホストの設定は変わらない
#include <array>

#include "Brickwall.h"
#include "Oversampler.h"

namespace dropa {

class Engine {
public:
    static constexpr int kChoices = 6;  // 1, 2, 4, 8, 16, 32 倍

    void prepare(double sampleRate) {
        plain_.prepare(sampleRate);
        guard_.prepare(sampleRate, 0.001);
        const int window = (std::max)(8, static_cast<int>(std::lround(sampleRate * 0.003)));
        for (int i = 0; i < kChoices - 1; ++i) {
            const int factor = 2 << i;
            High& high = high_[i];
            high.factor = factor;
            high.limiter.prepare(sampleRate * factor, window / sampleRate);
            for (auto& s : high.samplers) s.prepare(factor);
            // 高い側の遅れが元の1サンプルの整数倍になるよう、1点足す
            high.latency = 2 * Oversampler::kDelay + (high.limiter.latency() + 1) / factor + guard_.latency();
        }
        latency_ = (std::max)(plain_.latency(), high_[0].latency);  // 2倍が一番長い
        for (auto& line : dry_) line.assign(static_cast<std::size_t>(latency_) + 1, 0.0f);
        for (auto& line : pad_) line.assign(static_cast<std::size_t>(latency_) + 1, 0.0f);
        choice_ = 0;
        reset();
    }

    void reset() {
        plain_.reset();
        guard_.reset();
        for (High& high : high_) high.reset();
        for (auto& line : dry_) std::fill(line.begin(), line.end(), 0.0f);
        for (auto& line : pad_) std::fill(line.begin(), line.end(), 0.0f);
        at_ = 0;
    }

    int latency() const { return latency_; }

    float process(float* frame, int channels, float ceiling, double releaseMs, bool truePeak, bool bypass, bool autoRelease, int choice) {
        choice = (std::max)(0, (std::min)(kChoices - 1, choice));
        if (choice != choice_) {  // 切り替えた先に古い音が残らないようにする
            choice_ = choice;
            if (choice == 0) plain_.reset();
            else {
                guard_.reset();
                high_[choice - 1].reset();
            }
            for (auto& line : pad_) std::fill(line.begin(), line.end(), 0.0f);
        }
        const int size = static_cast<int>(dry_[0].size());
        for (int c = 0; c < channels; ++c) {
            if (!std::isfinite(frame[c])) frame[c] = 0.0f;
            dry_[c][at_] = frame[c];
        }
        float gain;
        int used;
        if (choice == 0) {
            gain = plain_.process(frame, channels, ceiling, releaseMs, truePeak, false, autoRelease);
            used = plain_.latency();
        } else {
            High& high = high_[choice - 1];
            const float limit = truePeak ? ceiling * Brickwall::kTruePeakMargin : ceiling;
            gain = high.process(frame, channels, limit, releaseMs, autoRelease);
            gain *= guard_.process(frame, channels, limit, releaseMs, truePeak, false, autoRelease);
            used = high.latency;
        }
        for (int c = 0; c < channels; ++c) {
            pad_[c][at_] = frame[c];
            frame[c] = bypass ? dry_[c][(at_ + size - latency_) % size] : pad_[c][(at_ + size - (latency_ - used)) % size];
        }
        at_ = (at_ + 1) % size;
        return bypass ? 1.0f : gain;
    }

private:
    struct High {
        void reset() {
            limiter.reset();
            for (auto& s : samplers) s.reset();
            carry[0] = carry[1] = 0.0f;
        }
        float process(float* frame, int channels, float limit, double releaseMs, bool autoRelease) {
            float points[2][32] = {}, done[2][32] = {};
            for (int c = 0; c < channels; ++c) samplers[c].up(frame[c], points[c]);
            float deepest = 1.0f;
            for (int p = 0; p < factor; ++p) {
                float one[2] = {points[0][p], points[1][p]};
                deepest = (std::min)(deepest, limiter.process(one, channels, limit, releaseMs, false, false, autoRelease));
                for (int c = 0; c < channels; ++c) {
                    done[c][p] = carry[c];
                    carry[c] = one[c];
                }
            }
            for (int c = 0; c < channels; ++c) frame[c] = samplers[c].down(done[c]);
            return deepest;
        }

        Limiter limiter;
        Oversampler samplers[2];
        float carry[2] = {};
        int factor = 2, latency = 0;
    };

    Brickwall plain_;
    Limiter guard_;
    std::array<High, kChoices - 1> high_;
    std::vector<float> dry_[2], pad_[2];
    int latency_ = 0, choice_ = 0, at_ = 0;
};

}  // namespace dropa
