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
        latency_ = plain_.latency();
        for (int i = 0; i < kChoices - 1; ++i) {
            high_[i].prepare(i + 1, sampleRate, window);
            high_[i].latency += guard_.latency();
            latency_ = (std::max)(latency_, high_[i].latency);
        }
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
            frame[c] = bypass ? dry_[c][wrap(at_ - latency_, size)] : pad_[c][wrap(at_ - (latency_ - used), size)];
        }
        if (++at_ == size) at_ = 0;
        return bypass ? 1.0f : gain;
    }

private:
    static int wrap(int index, int size) { return index < 0 ? index + size : index; }

    // 2倍ずつ段を重ねて増やす。1段目だけ急なフィルターで、後の段は元の音から遠いので短くてよい。
    // 下げ幅は増やした点の一番大きい値から元の速さで決め、点ごとになめらかにつないで掛ける
    struct High {
        static constexpr int kMaxStages = 5;

        void prepare(int count, double sampleRate, int window) {
            stages = count;
            factor = 1 << count;
            computer.prepare(sampleRate, window / sampleRate);
            int delay = 0;  // フィルターの遅れを、増やした側の点の数で数える
            for (int k = 0; k < stages; ++k) {
                const int taps = k == 0 ? 64 : 16;
                for (auto& channel : up) channel[k].prepare(taps);
                for (auto& channel : down) channel[k].prepare(taps);
                delay += taps * (factor >> k);  // 行きと帰りで taps / 2 ずつ
            }
            const int pad = (factor - delay % factor) % factor;  // 元の1サンプルの整数倍にそろえる
            for (auto& line : held) line.assign(static_cast<std::size_t>(factor * computer.window() + pad), 0.0f);
            latency = (delay + pad) / factor + computer.window();
            reset();
        }
        void reset() {
            computer.reset();
            for (auto* side : {&up, &down})
                for (auto& channel : *side)
                    for (int k = 0; k < stages; ++k) channel[k].reset();
            for (auto& line : held) std::fill(line.begin(), line.end(), 0.0f);
            at = 0;
            last = 1.0f;
        }
        float process(float* frame, int channels, float limit, double releaseMs, bool autoRelease) {
            float points[2][32] = {}, next[32];
            float peak = 0.0f;
            for (int c = 0; c < channels; ++c) {
                points[c][0] = frame[c];
                for (int k = 0; k < stages; ++k) {
                    for (int i = 0; i < (1 << k); ++i) up[c][k].up(points[c][i], next + i * 2);
                    std::copy(next, next + (2 << k), points[c]);
                }
                for (int p = 0; p < factor; ++p) peak = (std::max)(peak, std::abs(points[c][p]));
            }
            const float gain = computer.follow(peak, limit, releaseMs, autoRelease);
            const float slope = (gain - last) / static_cast<float>(factor);
            for (int p = 0; p < factor; ++p) {
                const float now = last + slope * static_cast<float>(p + 1);
                for (int c = 0; c < channels; ++c) {
                    float value = points[c][p];
                    std::swap(value, held[c][at]);
                    points[c][p] = (std::max)(-limit, (std::min)(limit, value * now));
                }
                if (++at == held[0].size()) at = 0;
            }
            last = gain;
            for (int c = 0; c < channels; ++c) {
                for (int k = stages - 1; k >= 0; --k)
                    for (int i = 0; i < (1 << k); ++i) points[c][i] = down[c][k].down(points[c] + i * 2);
                frame[c] = points[c][0];
            }
            return gain;
        }

        Limiter computer;
        Oversampler up[2][kMaxStages], down[2][kMaxStages];
        std::vector<float> held[2];
        std::size_t at = 0;
        float last = 1.0f;
        int factor = 2, stages = 1, latency = 0;
    };

    Brickwall plain_;
    Limiter guard_;
    std::array<High, kChoices - 1> high_;
    std::vector<float> dry_[2], pad_[2];
    int latency_ = 0, choice_ = 0, at_ = 0;
};

}  // namespace dropa
