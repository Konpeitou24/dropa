#include <algorithm>
#include <cmath>
#include <vector>

#include "Engine.h"
#include "LimiterParams.h"
#include "Loudness.h"
#include "OverCheck.h"

namespace dropa::fx::limiter {
namespace {

float dbToAmp(double db) { return static_cast<float>(std::pow(10.0, db / 20.0)); }

class LimiterDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        limiter_.prepare(sampleRate);
        loudness_.prepare(sampleRate);
        over_.prepare(limiter_.latency());
        smooth_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.01 * sampleRate)));  // つまみの段差を 10ms でならす
        frameLength_ = (std::max)(1, static_cast<int>(sampleRate / 200.0));        // 画面へは 5ms ごと
        reset();
    }
    void reset() override {
        limiter_.reset();
        loudness_.reset();
        over_.reset();
        over_seen_ = false;
        gain_ = ceiling_ = -1.0f;
        frame_ = {};
        filled_ = 0;
    }
    int latency() const override { return limiter_.latency(); }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values,
                 History& history) override {
        // Threshold を超えた分が抑えられ、そこが Ceiling の大きさになるまで持ち上がる
        const float gain = dbToAmp(ceilingDb(values[kCeiling]) - ceilingDb(values[kThreshold]));
        const float ceiling = dbToAmp(ceilingDb(values[kCeiling]));
        if (gain_ < 0.0f) {
            gain_ = gain;
            ceiling_ = ceiling;
        }
        const double release = releaseMs(values[kRelease]);
        const bool truePeak = values[kTruePeak] >= 0.5, bypass = values[kBypass] >= 0.5;
        const bool autoRelease = values[kAutoRelease] >= 0.5;
        const int oversampling = oversamplingChoice(values[kOversampling]);
        if (history.restarts() != restarts_) {
            restarts_ = history.restarts();
            loudness_.restart();
            history.setLoudness({loudness_.momentary(), loudness_.shortTerm(), loudness_.integrated()});
        }
        for (int i = 0; i < samples; ++i) {
            gain_ += (gain - gain_) * smooth_;
            ceiling_ += (ceiling - ceiling_) * smooth_;
            float x[2] = {};
            for (int c = 0; c < channels; ++c) {
                x[c] = in[c][i] * (bypass ? 1.0f : gain_);
                if (std::isfinite(x[c])) frame_.in = (std::max)(frame_.in, std::abs(x[c]));
            }
            frame_.gain = (std::min)(frame_.gain, limiter_.process(x, channels, ceiling_, release, truePeak, bypass, autoRelease, oversampling));
            for (int c = 0; c < channels; ++c) {
                out[c][i] = x[c];
                frame_.out = (std::max)(frame_.out, std::abs(x[c]));
            }
            over_seen_ |= over_.push(x, channels, ceiling_, truePeak);
            if (loudness_.push(x, channels))
                history.setLoudness({loudness_.momentary(), loudness_.shortTerm(), loudness_.integrated()});
            if (++filled_ >= frameLength_) {
                history.push(frame_);
                if (over_seen_) history.reportOver();
                over_seen_ = false;
                frame_ = {};
                filled_ = 0;
            }
        }
    }

private:
    Engine limiter_;
    OverCheck over_;  // 出ていく音が天井を超えていないか、処理とは別に確かめる
    bool over_seen_ = false;
    dropa::LoudnessMeter loudness_;  // 出ていく音を測る
    unsigned restarts_ = 0;
    Frame frame_;
    float smooth_ = 0.0f, gain_ = -1.0f, ceiling_ = -1.0f;
    int frameLength_ = 240, filled_ = 0;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<LimiterDsp>(); }

}  // namespace dropa::fx::limiter
