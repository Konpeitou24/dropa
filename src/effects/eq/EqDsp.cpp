// EQ の音の処理。切り替えはなめらかにつなぎ、プツッと鳴らさない
#include <algorithm>
#include <cmath>

#include "../limiter/OverCheck.h"
#include "EqFilter.h"
#include "Oversampler.h"

namespace dropa::fx::eq {
namespace {

constexpr int kStep = 16;  // この数ごとに、つまみへ少しずつ近づける

struct Band {
    double freq = 0.0, gain = 0.5, q = 0.0;  // 0〜1
    double amount = 0.0;                     // 効き具合。0 なら通らない
    int type = kBell, channel = kStereo, slope = kAnalog;
    Chain c;
    State state[2][kSections];
    void clear() {
        for (auto& side : state)
            for (State& s : side) s = State{};
    }
};

class EqDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        sampleRate_ = sampleRate;
        follow_ = 1.0 - std::exp(-kStep / (0.008 * sampleRate));
        over_.prepare(0);
        reset();
    }
    void reset() override {
        for (Band& band : bands_) band = Band{};
        for (Oversampler& o : resamplers_) o.reset();
        over_.reset();
        fresh_ = true;
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values, History& history) override {
        history.scope.sampleRate.store(static_cast<float>(sampleRate_), std::memory_order_relaxed);
        for (int done = 0; done < samples; done += kStep) {
            update(values);
            float peak[4] = {};
            bool over = false;
            const int end = (std::min)(samples, done + kStep);
            for (int i = done; i < end; ++i) {
                double dry[2] = {in[0][i], channels > 1 ? in[1][i] : in[0][i]};
                for (double& x : dry)
                    if (!std::isfinite(x)) x = 0.0;
                double up[2][8];
                for (int c = 0; c < 2; ++c) resamplers_[c].up(dry[c], stages_, up[c]);
                for (int k = 0; k < (1 << stages_); ++k) {
                    double one[2] = {up[0][k], up[1][k]};
                    for (int n = 0; n < active_; ++n) apply(*list_[n], one, channels);
                    up[0][k] = one[0];
                    up[1][k] = one[1];
                }
                const double wet[2] = {resamplers_[0].down(up[0], stages_), resamplers_[1].down(up[1], stages_)};
                for (int c = 0; c < channels; ++c) out[c][i] = static_cast<float>(dry[c] + (wet[c] * output_ - dry[c]) * mix_);
                peak[0] = (std::max)(peak[0], static_cast<float>(std::abs(dry[0])));
                peak[1] = (std::max)(peak[1], static_cast<float>(std::abs(dry[1])));
                peak[2] = (std::max)(peak[2], std::abs(out[0][i]));
                peak[3] = (std::max)(peak[3], std::abs(out[channels > 1 ? 1 : 0][i]));
                const float frame[2] = {out[0][i], out[channels > 1 ? 1 : 0][i]};
                over |= over_.push(frame, channels, 1.0f, true);  // サンプルの間の山も見て、0dB 超えを調べる
                history.scope.push(channels > 1 ? (out[0][i] + out[1][i]) * 0.5f : out[0][i]);
            }
            for (int m = 0; m < 4; ++m) history.meter(m, peak[m]);
            if (over) history.reportOver();
        }
    }

private:
    void update(const double* values) {
        const double follow = fresh_ ? 1.0 : follow_;
        const auto toward = [follow](double& now, double goal) {
            now += (goal - now) * follow;
            if (std::abs(goal - now) < 1e-5) now = goal;
        };
        // 倍率を変える時は、一度元の音にしてから切り替える
        const int stages = stagesOf(values[kOversample]);
        if (fresh_ || (stages != stages_ && mix_ == 0.0)) {
            if (stages != stages_) {
                for (Band& band : bands_) band.clear();
                for (Oversampler& o : resamplers_) o.reset();
            }
            stages_ = stages;
        }
        active_ = 0;
        for (int i = 0; i < kBands; ++i) {
            const double* v = values + id(i, 0);
            Band& band = bands_[i];
            const int type = typeOf(v[kType]), channel = channelOf(v[kChannel]), slope = slopeOf(values[kSlope + i]);
            const bool on = v[kOn] >= 0.5;
            // 消えている間に値を合わせる。入れた直後に周波数が流れないようにする
            if (band.amount == 0.0) {
                if (!on) continue;
                band.freq = v[kFreq];
                band.gain = v[kGain];
                band.q = v[kQ];
                band.type = type;
                band.channel = channel;
                band.slope = slope;
                band.clear();
            }
            // 形や掛ける所を変える時は、一度消してから切り替える
            const bool same = type == band.type && channel == band.channel && (!isCut(type) || slope == band.slope);
            toward(band.amount, on && same ? 1.0 : 0.0);
            if (band.amount == 0.0) continue;
            toward(band.freq, v[kFreq]);
            toward(band.gain, v[kGain]);
            toward(band.q, v[kQ]);
            band.c = chain(band.type, band.slope, freqHz(band.freq), gainDb(band.gain), qOf(band.q), sampleRate_ * (1 << stages_));
            list_[active_++] = &band;
        }
        double output = std::pow(10.0, gainDb(values[kOutput]) / 20.0);
        toward(output_, output);
        toward(mix_, values[kBypass] >= 0.5 || stages != stages_ ? 0.0 : 1.0);
        fresh_ = false;
    }

    static void apply(Band& band, double* wet, int channels) {
        const auto blend = [&band](State* state, double x) {
            double y = x;
            for (int i = 0; i < band.c.count; ++i) y = state[i].run(band.c.s[i], y);
            return x + (y - x) * band.amount;
        };
        if (channels < 2) {
            if (band.channel != kSide && band.channel != kRight) wet[0] = wet[1] = blend(band.state[0], wet[0]);
            return;
        }
        switch (band.channel) {
            case kStereo: wet[0] = blend(band.state[0], wet[0]); wet[1] = blend(band.state[1], wet[1]); break;
            case kLeft: wet[0] = blend(band.state[0], wet[0]); break;
            case kRight: wet[1] = blend(band.state[1], wet[1]); break;
            default: {
                double mid = (wet[0] + wet[1]) * 0.5, side = (wet[0] - wet[1]) * 0.5;
                double& target = band.channel == kMid ? mid : side;
                target = blend(band.state[0], target);
                wet[0] = mid + side;
                wet[1] = mid - side;
            }
        }
    }

    Band bands_[kBands];
    Band* list_[kBands] = {};
    int active_ = 0, stages_ = 1;
    Oversampler resamplers_[2];
    limiter::OverCheck over_;
    double sampleRate_ = 48000.0, follow_ = 0.04, output_ = 1.0, mix_ = 1.0;
    bool fresh_ = true;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<EqDsp>(); }

}  // namespace dropa::fx::eq
