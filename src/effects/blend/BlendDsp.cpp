// Dropa Blend の音。そのままの音と色付けした音を MIX で混ぜる。
// 画面へは History のメーター 2 と 3 に左右の出力を入れる
#include <algorithm>
#include <cmath>

#include "../eq/Oversampler.h"
#include "../limiter/OverCheck.h"
#include "BlendParams.h"
#include "Colour.h"
#include "Finish.h"

namespace dropa::fx::blend {
namespace {

constexpr int kStages4x = 2;

class BlendDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        rate_ = sampleRate > 0 ? sampleRate : 48000.0;
        over_.prepare(0);
        colour_.prepare(rate_ * 4);
        finish_.prepare(rate_);
        reset();
    }
    void reset() override {
        for (auto& o : over4_) o.reset();
        over_.reset();
        colour_.reset();
        finish_.reset();
        started_ = false;
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values,
                 History& history) override {
        const double mix = values[kMix], trim = std::pow(10.0, outDb(values[kTrueOut]) / 20.0);
        const double on = values[kBypass] >= 0.5 ? 0.0 : 1.0;
        if (!started_) {
            mix_ = mix;
            trim_ = trim;
            on_ = on;
            started_ = true;
        }
        const double ease = 1.0 - std::exp(-1.0 / (0.01 * rate_));
        double side[2] = {};
        bool over = false;
        for (int i = 0; i < samples; ++i) {
            mix_ += (mix - mix_) * ease;
            trim_ += (trim - trim_) * ease;
            on_ += (on - on_) * ease;
            const float dry[2] = {in[0][i], in[channels > 1 ? 1 : 0][i]};
            double up[2][8] = {};
            for (int c = 0; c < channels; ++c) over4_[c].up(dry[c], kStages4x, up[c]);
            for (int n = 0; n < 4; ++n) {
                double coloured[2] = {up[0][n], up[1][n]};
                colour_.run(coloured, channels, values[kTransformer], values[kSaturation], values[kPressure]);
                for (int c = 0; c < channels; ++c) up[c][n] += (coloured[c] - up[c][n]) * mix_;
            }
            double wet[2] = {};
            for (int c = 0; c < channels; ++c) wet[c] = over4_[c].down(up[c], kStages4x);
            finish_.run(wet, dry, channels, values[kAuto] >= 0.5);
            float frame[2] = {};
            for (int c = 0; c < channels; ++c) {
                out[c][i] = static_cast<float>(dry[c] + (wet[c] * trim_ - dry[c]) * on_);
                frame[c] = out[c][i];
                side[c] = (std::max)(side[c], static_cast<double>(std::abs(frame[c])));
            }
            over |= over_.push(frame, channels, 1.0f, true);
        }
        history.meter(2, static_cast<float>(side[0]));
        history.meter(3, static_cast<float>(side[channels > 1 ? 1 : 0]));
        if (over) history.reportOver();
    }

private:
    double rate_ = 48000.0;
    eq::Oversampler over4_[2];
    limiter::OverCheck over_;
    Colour colour_;
    Finish finish_;
    double mix_ = 1, trim_ = 1, on_ = 1;
    bool started_ = false;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<BlendDsp>(); }

}  // namespace dropa::fx::blend
