// Dropa Oneknob Comp の音。
// 曲の大きさを聴き続けて、しきい値をそこから決める(入る音が大きくても小さくても同じ効き方)。
// コンプを最大4段つないで少しずつ掛け、OTT の時は低・中・高に分けて上げ下げを足す。最後に大きさを戻す
#include <algorithm>
#include <cmath>

#include "OneknobParams.h"

namespace dropa::fx::oneknob {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Linkwitz-Riley 4次(バターワース2次を2回)
struct Split {
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run(double x) {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Biquad low[2], high[2];
    void set(double hz, double rate) {
        const double w = 2 * kPi * (std::min)(hz, rate * 0.45) / rate, c = std::cos(w), a = std::sin(w) / std::sqrt(2.0);
        const double n = 1 + a;
        for (Biquad& f : low) f = {(1 - c) / 2 / n, (1 - c) / n, (1 - c) / 2 / n, -2 * c / n, (1 - a) / n, 0, 0};
        for (Biquad& f : high) f = {(1 + c) / 2 / n, -(1 + c) / n, (1 + c) / 2 / n, -2 * c / n, (1 - a) / n, 0, 0};
    }
    void run(double x, double& lo, double& hi) {
        lo = low[1].run(low[0].run(x));
        hi = high[1].run(high[0].run(x));
    }
};

// 段ごとの性格。offset は曲の大きさからのしきい値(dB)、時間は ms
struct Stage {
    double offset, ratio, attack, release;
};
constexpr Stage kStage[kStages] = {
    {-4.0, 3.0, 28, 160},  // 大きい所をならす
    {-6.0, 2.8, 14, 80},   // 粒をそろえる
    {-8.0, 3.5, 50, 380},  // 全体を持ち上げる下地
    {-8.0, 8.0, 3, 45},    // つぶして張り付ける
};
constexpr double kBandTarget[3] = {-3.0, -4.0, -9.0};  // OTT の帯ごとの狙いの大きさ(曲の大きさから)

double follow(double ms, double rate) { return 1.0 - std::exp(-1.0 / (ms * 0.001 * rate)); }
double toDb(double power) { return 10.0 * std::log10(power + 1e-12); }
double toGain(double db) { return std::pow(10.0, db / 20.0); }
// しきい値のまわりをなめらかに曲げた超過分
double knee(double over) {
    constexpr double kWidth = 8.0;
    if (over <= -kWidth / 2) return 0;
    if (over >= kWidth / 2) return over;
    return (over + kWidth / 2) * (over + kWidth / 2) / (2 * kWidth);
}

class OneknobDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        rate_ = sampleRate > 0 ? sampleRate : 48000.0;
        reset();
    }
    void reset() override {
        for (int c = 0; c < 2; ++c) {
            lowSplit_[c].set(150, rate_);
            highSplit_[c].set(3500, rate_);
            align_[c].set(3500, rate_);
        }
        for (int k = 0; k < kStages; ++k) power_[k] = reduce_[k] = usual_[k] = 0;
        for (int b = 0; b < 3; ++b) band_[b] = bandGain_[b] = 0;
        reference_ = -18;
        lifted_ = 0;
        loud_ = 0;
        inPower_ = outPower_ = 0;
        highUsual_ = 1;
        makeup_ = 1;
        heard_ = 0;
        started_ = false;
        blockIn_ = blockOut_ = 0;
        blockGain_ = 1;
        blockAt_ = 0;
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values,
                 History& history) override {
        const double amount = values[kAmount], ott = values[kOtt] >= 0.5 ? 1.0 : 0.0;
        const double high = values[kSoftHigh] >= 0.5 ? 0.3 : 1.0, on = values[kBypass] >= 0.5 ? 0.0 : 1.0;
        if (!started_) {
            amount_ = amount;
            ott_ = ott;
            high_ = high;
            on_ = on;
            started_ = true;
        }
        const double ease = follow(10, rate_), window = follow(6, rate_);
        const double rise = follow(250, rate_), fall = follow(2500, rate_), usual = follow(700, rate_);
        const double slow = follow(600, rate_), glide = follow(200, rate_);
        double attack[kStages], release[kStages];
        for (int k = 0; k < kStages; ++k) {
            attack[k] = follow(kStage[k].attack, rate_);
            release[k] = follow(kStage[k].release, rate_);
        }
        const double bandAttack = follow(6, rate_), bandRelease = follow(70, rate_);
        const int blockSize = static_cast<int>(rate_ / 200);

        for (int i = 0; i < samples; ++i) {
            amount_ += (amount - amount_) * ease;
            ott_ += (ott - ott_) * ease;
            high_ += (high - high_) * ease;
            on_ += (on - on_) * ease;
            const double dry[2] = {in[0][i], in[channels > 1 ? 1 : 0][i]};
            double part[2][3] = {};
            double power = 0;
            for (int c = 0; c < channels; ++c) {
                double low, rest, mid, top, a, b;
                lowSplit_[c].run(dry[c], low, rest);
                highSplit_[c].run(rest, mid, top);
                align_[c].run(low, a, b);  // 低域も同じだけ位相を回して、足した時に崩れないようにする
                part[c][0] = a + b;
                part[c][1] = mid;
                part[c][2] = top;
                power = (std::max)(power, dry[c] * dry[c]);
            }
            // 曲の大きさ。静かな間は覚えたままにする
            loud_ += (power - loud_) * window;
            const double level = toDb(loud_);
            if (level > -55) reference_ += (level - reference_) * (level > reference_ ? rise : fall);

            // 段を順に通す。前の段で下がった分の「いつもの量」は戻してから次の段が聴く
            double total = 0, feed = power;
            for (int k = 0; k < kStages; ++k) {
                const double strength = stageAmount(amount_, k);
                power_[k] += (feed - power_[k]) * window;
                const double ratio = 1 + (kStage[k].ratio - 1) * strength;
                const double over = knee(toDb(power_[k]) - reference_ - kStage[k].offset);
                const double want = over * (1 - 1 / ratio);
                // 深く回すほど、山をつかまえるのも早くする
                const double quick = want > reduce_[k] ? (std::min)(attack[k] * (1 + 3 * amount_ * amount_ * amount_), 1.0) : release[k];
                reduce_[k] += (want - reduce_[k]) * quick;
                usual_[k] += (reduce_[k] - usual_[k]) * usual;
                total += reduce_[k];
                feed *= std::pow(10.0, (usual_[k] - reduce_[k]) / 10.0);
            }
            double gain = toGain(-total);
            // 深く掛ける時は、小さい所を持ち上げて体を太くする
            const double deep = std::clamp((amount_ - 0.4) / 0.6, 0.0, 1.0);
            const double quiet = reference_ - 6 - level;
            if (quiet > 0 && level > -55) lifted_ += ((std::min)(quiet * 0.35, 5.0) * deep - lifted_) * attack[1];
            else lifted_ -= lifted_ * attack[0];
            gain *= toGain(lifted_);

            double bandGain[3] = {1, 1, 1};
            const double depth = ott_ * std::pow(amount_, 1.1) * 0.6;
            for (int b = 0; b < 3; ++b) {
                double p = 0;
                for (int c = 0; c < channels; ++c) p = (std::max)(p, part[c][b] * part[c][b]);
                band_[b] += (p - band_[b]) * window;
                const double at = toDb(band_[b]), target = reference_ + kBandTarget[b];
                double move = at > target ? -(at - target) * 0.75 : (std::min)((target - at) * 0.5, 12.0);
                if (at < reference_ - 45) move = 0;  // ほぼ無音は持ち上げない
                bandGain_[b] += (move - bandGain_[b]) * (move < bandGain_[b] ? bandAttack : bandRelease);
                bandGain[b] = toGain(bandGain_[b] * depth);
            }

            // 高い所は、ボタンを押すと揺れ幅だけを小さくする(音色の明るさは変えない)
            double highGain = gain * bandGain[2];
            highUsual_ += (highGain - highUsual_) * usual;
            highGain = highUsual_ + (highGain - highUsual_) * high_;

            double wet[2] = {};
            double wetPower = 0;
            for (int c = 0; c < channels; ++c) {
                wet[c] = part[c][0] * gain * bandGain[0] + part[c][1] * gain * bandGain[1] + part[c][2] * highGain;
                wetPower += wet[c] * wet[c];
            }
            // 出口の大きさは、入った時に合わせる
            double source = 0;
            for (int c = 0; c < channels; ++c) source += dry[c] * dry[c];
            if (source > 2e-5 * channels) {
                heard_ += 1;
                // 鳴り始めは早く覚える
                const double step = (std::max)(slow, 1.0 / heard_);
                inPower_ += (source - inPower_) * step;
                outPower_ += (wetPower - outPower_) * step;
            }
            const double want = outPower_ > 1e-9 ? std::clamp(std::sqrt(inPower_ / outPower_), 0.25, 16.0) : 1.0;
            makeup_ += (want - makeup_) * glide;

            float peakOut = 0;
            for (int c = 0; c < channels; ++c) {
                double y = wet[c] * makeup_;
                // 0 dB を超えそうな山だけ丸める
                const double size = std::abs(y);
                if (size > 0.85) y = std::copysign(0.85 + 0.14 * std::tanh((size - 0.85) / 0.14), y);
                out[c][i] = static_cast<float>(on_ > 0.9999 ? y : dry[c] + (y - dry[c]) * on_);
                peakOut = (std::max)(peakOut, std::abs(out[c][i]));
            }
            if (on_ < 0.0001)
                for (int c = 0; c < channels; ++c) out[c][i] = static_cast<float>(dry[c]);

            // 画面には 5ms ごとに、大きさと下げている量を送る
            blockIn_ = (std::max)(blockIn_, static_cast<float>(std::sqrt(power)));
            blockOut_ = (std::max)(blockOut_, peakOut);
            blockGain_ = (std::min)(blockGain_, static_cast<float>(toGain(-total * on_)));
            if (++blockAt_ >= blockSize) {
                history.push({blockIn_, blockOut_, blockGain_, 0.0f});
                blockIn_ = blockOut_ = 0;
                blockGain_ = 1;
                blockAt_ = 0;
            }
        }
    }

private:
    double rate_ = 48000.0;
    Split lowSplit_[2], highSplit_[2], align_[2];
    double power_[kStages] = {}, reduce_[kStages] = {}, usual_[kStages] = {};
    double band_[3] = {}, bandGain_[3] = {};
    double reference_ = -18, loud_ = 0, lifted_ = 0, highUsual_ = 1;
    double inPower_ = 0, outPower_ = 0, makeup_ = 1, heard_ = 0;
    double amount_ = 0, ott_ = 0, high_ = 1, on_ = 1;
    bool started_ = false;
    float blockIn_ = 0, blockOut_ = 0, blockGain_ = 1;
    int blockAt_ = 0;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<OneknobDsp>(); }

}  // namespace dropa::fx::oneknob
