#pragma once
// ラウドネス(LUFS)の計測。ITU-R BS.1770 の重み付けとゲートに沿う。
// 瞬間は 0.4 秒、短時間は 3 秒、全体は静かな所を除いた平均。測れない間は kSilent
#include <algorithm>
#include <array>
#include <cmath>

namespace dropa {

class LoudnessMeter {
public:
    static constexpr float kSilent = -100.0f;

    void prepare(double sampleRate) {
        constexpr double pi = 3.141592653589793;
        // 1段目は高い音を持ち上げる形、2段目は低い音を落とす形
        double k = std::tan(pi * 1681.974450955533 / sampleRate), q = 0.7071752369554196;
        const double high = std::pow(10.0, 3.999843853973347 / 20.0), band = std::pow(high, 0.4996667741545416);
        double a0 = 1.0 + k / q + k * k;
        shelf_ = {(high + band * k / q + k * k) / a0, 2.0 * (k * k - high) / a0, (high - band * k / q + k * k) / a0,
                  2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
        k = std::tan(pi * 38.13547087602444 / sampleRate);
        q = 0.5003270373238773;
        a0 = 1.0 + k / q + k * k;
        cut_ = {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
        step_ = static_cast<int>(std::lround(sampleRate / 10.0));  // 0.1 秒ごとに区切る
        reset();
    }

    void reset() {
        for (auto& channel : state_) channel = {};
        recent_.fill(0.0);
        sum_ = 0.0;
        filled_ = blocks_ = 0;
        momentary_ = shortTerm_ = kSilent;
        restart();
    }

    // 全体の値だけを測り直す
    void restart() {
        counts_.fill(0);
        energies_.fill(0.0);
        integrated_ = kSilent;
        since_ = 0;
    }

    // 1サンプル分。値が新しくなった時は true
    bool push(const float* frame, int channels) {
        for (int c = 0; c < channels; ++c) {
            State& s = state_[c];
            const double y = s.cut.run(cut_, s.shelf.run(shelf_, frame[c]));
            sum_ += y * y;
        }
        if (++filled_ < step_) return false;
        recent_[blocks_ % recent_.size()] = sum_ / step_;
        ++blocks_;
        ++since_;
        sum_ = 0.0;
        filled_ = 0;
        const double short4 = mean(4);
        momentary_ = blocks_ >= 4 ? level(short4) : kSilent;
        shortTerm_ = blocks_ >= 30 ? level(mean(30)) : kSilent;
        if (since_ >= 4) gate(short4);
        return true;
    }

    float momentary() const { return momentary_; }
    float shortTerm() const { return shortTerm_; }
    float integrated() const { return integrated_; }

private:
    static constexpr int kBins = 900;  // -70〜+20 を 0.1 きざみ

    struct Filter {
        double b0, b1, b2, a1, a2;
    };
    struct Memory {
        double z1 = 0.0, z2 = 0.0;
        double run(const Filter& f, double x) {
            const double y = f.b0 * x + z1;
            z1 = f.b1 * x - f.a1 * y + z2;
            z2 = f.b2 * x - f.a2 * y;
            if (!std::isfinite(y)) z1 = z2 = 0.0;
            return std::isfinite(y) ? y : 0.0;
        }
    };
    struct State {
        Memory shelf, cut;
    };

    static float level(double energy) {
        return energy > 1e-10 ? static_cast<float>(-0.691 + 10.0 * std::log10(energy)) : kSilent;
    }
    double mean(int count) const {
        double total = 0.0;
        for (int i = 1; i <= count && i <= blocks_; ++i) total += recent_[(blocks_ - i) % recent_.size()];
        return total / count;
    }
    // -70 未満を除き、残りの平均より 10 下を下回る区間も除いて平均する
    void gate(double energy) {
        const float loud = level(energy);
        if (loud >= -70.0f) {
            const int bin = (std::min)(kBins - 1, static_cast<int>((loud + 70.0f) * 10.0f));
            ++counts_[bin];
            energies_[bin] += energy;
        }
        double total = 0.0;
        long long count = 0;
        for (int i = 0; i < kBins; ++i) {
            total += energies_[i];
            count += counts_[i];
        }
        if (count == 0) return;
        const float gateAt = level(total / count) - 10.0f;
        total = 0.0;
        count = 0;
        for (int i = (std::max)(0, static_cast<int>((gateAt + 70.0f) * 10.0f)); i < kBins; ++i) {
            total += energies_[i];
            count += counts_[i];
        }
        if (count > 0) integrated_ = level(total / count);
    }

    Filter shelf_{}, cut_{};
    State state_[2];
    std::array<double, 30> recent_{};
    std::array<long long, kBins> counts_{};
    std::array<double, kBins> energies_{};
    double sum_ = 0.0;
    int step_ = 4800, filled_ = 0, blocks_ = 0, since_ = 0;
    float momentary_ = kSilent, shortTerm_ = kSilent, integrated_ = kSilent;
};

}  // namespace dropa
