// FET コンプ。出ていく方の大きさを見て下げる(フィードバック型)。しきい値は固定で、入れる大きさで効き方を決める。
// レシオが高いほどしきい値は上がり、角は硬くなる。大きく長く下げた後はゆっくり戻る。
// 全押しは、掛かり始めが遅れて山が抜け、歪みが強くなる。
// MIX(kSend)は、かける前の音(下の段を通した物)との混ぜ具合。コンプ側と同じ倍の速さで混ぜるので、打ち消し合わない。
// AUTO は、かける前と同じ大きさに聞こえるように最後の音量を合わせる。
// 画面へは History のメーター 0 に下げた量(dB)、1 に出力、2 と 3 に左右の出力を入れる
#include <algorithm>
#include <cmath>

#include "../eq/Oversampler.h"
#include "../limiter/OverCheck.h"
#include "Comp76Colour.h"
#include "Comp76Params.h"

namespace dropa::fx::comp76 {
namespace {

constexpr int kStages4x = 2;

struct Curve {
    double ratio, threshold, knee;
};
constexpr Curve kCurves[kRatios] = {{4, -18, 8}, {8, -16, 6}, {12, -14, 4}, {20, -12, 3}, {20, -19, 2}};

double gainOf(double db) { return std::pow(10.0, db / 20.0); }

// 次の下げ量を解く。g = (1-a)*前 + a*曲線(入力 - g) を満たす g(遅れの無いフィードバック)
double solve(double before, double over, double a, double k, double knee) {
    const double held = (1.0 - a) * before;
    const double straight = (held + a * k * over) / (1.0 + a * k);
    if (over - straight >= knee / 2) return straight;
    const double c = over + knee / 2 - held;
    if (c <= 0) return held;
    const double q = a * k / (2 * knee);
    const double p = (std::sqrt(1.0 + 4 * q * c) - 1.0) / (2 * q);
    return over + knee / 2 - p;
}

// 大きすぎる所は丸く抑え、少しだけ偶数と奇数の倍音を足す
double colour(double v, double even, double odd) {
    const double m = std::abs(v);
    if (m > 0.9) v = std::copysign(0.9 + 0.6 * std::tanh((m - 0.9) / 0.6), v);
    return v + even * v * v - odd * v * v * v;
}

class Comp76Dsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        rate_ = sampleRate > 0 ? sampleRate : 48000.0;
        over_.prepare(0);
        colour_.prepare(rate_ * 4);
        reset();
    }
    void reset() override {
        for (auto& o : over4_) o.reset();
        over_.reset();
        colour_.reset();
        inPower_ = outPower_ = 0;
        match_ = 1;
        fast_ = slow_ = 0;
        for (int c = 0; c < 2; ++c) last_[c] = held_[c] = 0;
        started_ = false;
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values,
                 History& history) override {
        const int ratio = ratioOf(values[kRatio]);
        const Curve curve = kCurves[ratio];
        const bool all = ratio == kAll;
        const double k = curve.ratio - 1.0, fs = rate_ * 4;
        // 掛かる速さは、出力を見る回り込みで (1+k) 倍になる分を戻しておく。全押しはさらに遅れる
        const double attack = 1.0 - std::exp(-1.0 / (attackSeconds(values[kAttack]) * (all ? 4.0 : 1.0) * (1.0 + k) * fs));
        const double back = releaseSeconds(values[kRelease]);
        const double release = 1.0 - std::exp(-1.0 / (back * fs));
        const double charge = 1.0 - std::exp(-1.0 / (0.15 * fs)), drain = 1.0 - std::exp(-1.0 / (back * 5.0 * fs));
        const double in_ = gainOf(inputDb(values[kInput])), out_ = gainOf(outputDb(values[kOutput]));
        const double mix = values[kBypass] >= 0.5 ? 0.0 : 1.0;
        const double send = values[kSend], trim = gainOf(outputDb(values[kTrueOut]));
        const double tone = values[kTransformer], warm = values[kSaturation], push = values[kPressure];
        const bool match = values[kAuto] >= 0.5;
        const double slow = 1.0 - std::exp(-1.0 / (0.4 * rate_)), glide = 1.0 - std::exp(-1.0 / (0.3 * rate_));
        if (!started_) {
            input_ = in_;
            output_ = out_;
            mix_ = mix;
            send_ = send;
            trim_ = trim;
            started_ = true;
        }
        const double ease = 1.0 - std::exp(-1.0 / (0.01 * rate_));
        const double block = std::exp(-2.0 * 3.14159265358979 * 5.0 / rate_);  // 直流を抜く
        double most = 0, loud = 0, side[2] = {};
        bool over = false;
        for (int i = 0; i < samples; ++i) {
            input_ += (in_ - input_) * ease;
            output_ += (out_ - output_) * ease;
            mix_ += (mix - mix_) * ease;
            send_ += (send - send_) * ease;
            trim_ += (trim - trim_) * ease;
            const float dry[2] = {in[0][i], in[channels > 1 ? 1 : 0][i]};
            double up[2][8] = {};
            for (int c = 0; c < channels; ++c) over4_[c].up(dry[c], kStages4x, up[c]);
            for (int n = 0; n < 4; ++n) {
                double plain[2] = {up[0][n], up[1][n]};
                double peak = 0;
                for (int c = 0; c < channels; ++c) {
                    up[c][n] *= input_;
                    peak = (std::max)(peak, std::abs(up[c][n]));
                }
                const double level = 20.0 * std::log10(peak + 1e-9) - curve.threshold;
                double next = solve(fast_, level, attack, k, curve.knee);
                if (next <= fast_) next = solve(fast_, level, release, k, curve.knee);
                fast_ = next;
                slow_ += (fast_ - slow_) * (fast_ > slow_ ? charge : drain);
                const double down = (std::max)(fast_, slow_ * 0.8);
                const double gain = gainOf(-down), much = (std::min)(down, 20.0);
                const double even = 0.006 + 0.0015 * much + (all ? 0.08 : 0.0), odd = 0.004 + 0.0004 * much + (all ? 0.08 : 0.0);
                colour_.run(plain, channels, tone, warm, push);
                for (int c = 0; c < channels; ++c)
                    up[c][n] = colour(up[c][n] * gain, even, odd) * output_ * (1.0 - send_) + plain[c] * send_;
                most = (std::max)(most, down);
            }
            double wet[2] = {};
            double heard = 0, source = 0;
            for (int c = 0; c < channels; ++c) {
                const double v = over4_[c].down(up[c], kStages4x);
                held_[c] = v - last_[c] + block * held_[c];
                last_[c] = v;
                wet[c] = held_[c];
                heard += wet[c] * wet[c];
                source += static_cast<double>(dry[c]) * dry[c];
            }
            // 無音の間は測り直さない(次の音で急に大きくしない)
            if (source > 2e-5 * channels) {
                inPower_ += (source - inPower_) * slow;
                outPower_ += (heard - outPower_) * slow;
            }
            const double want = match && outPower_ > 1e-9 ? std::clamp(std::sqrt(inPower_ / outPower_), 0.063, 16.0) : 1.0;
            match_ += (want - match_) * glide;
            float frame[2] = {};
            for (int c = 0; c < channels; ++c) {
                out[c][i] = static_cast<float>(dry[c] + (wet[c] * match_ * trim_ - dry[c]) * mix_);
                frame[c] = out[c][i];
                side[c] = (std::max)(side[c], static_cast<double>(std::abs(frame[c])));
                loud = (std::max)(loud, side[c]);
            }
            over |= over_.push(frame, channels, 1.0f, true);
        }
        history.meter(0, static_cast<float>(mix > 0 ? most : 0.0));
        history.meter(1, static_cast<float>(loud));
        history.meter(2, static_cast<float>(side[0]));
        history.meter(3, static_cast<float>(side[channels > 1 ? 1 : 0]));
        if (over) history.reportOver();
    }

private:
    double rate_ = 48000.0;
    eq::Oversampler over4_[2];
    limiter::OverCheck over_;
    Colour colour_;
    double send_ = 0, trim_ = 1, match_ = 1, inPower_ = 0, outPower_ = 0;
    double fast_ = 0, slow_ = 0, last_[2] = {}, held_[2] = {};
    double input_ = 1, output_ = 1, mix_ = 1;
    bool started_ = false;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<Comp76Dsp>(); }

}  // namespace dropa::fx::comp76
