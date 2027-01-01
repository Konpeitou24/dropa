// 音量を上げ下げするだけ。0 dB では音に一切手を加えず、途中で音を削ることもしない
#include <algorithm>
#include <cmath>
#include <cstring>

#include "GainParams.h"

namespace dropa::fx::gain {
namespace {

class GainDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        rate_ = sampleRate;
        smooth_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * sampleRate)));  // 5ms でならす
        reset();
    }
    void reset() override {
        fresh_ = true;
        frame_ = Frame{};
        filled_ = 0;
        sum_ = 0.0;
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values, History& history) override {
        const float target = values[kBypass] >= 0.5 ? 1.0f : static_cast<float>(std::pow(10.0, gainDb(values[kGain]) / 20.0));
        if (fresh_) now_ = target;  // 鳴らし始めは、その音量から
        fresh_ = false;
        // メーターと AUTO 用に、ブロックの大きさによらず 10ms ごとにまとめる
        const int step = (std::max)(1, static_cast<int>(rate_ / 100.0));
        for (int from = 0, to = 0; from < samples; from = to) {
            to = (std::min)(samples, from + step - filled_);
            double sum = 0.0;
            for (int c = 0; c < channels; ++c) {
                for (int i = from; i < to; ++i) {
                    sum += static_cast<double>(in[c][i]) * in[c][i];
                    frame_.in = (std::max)(frame_.in, std::abs(in[c][i]));
                }
            }
            sum_ += sum / (std::max)(1, channels);
            if (now_ == target && target == 1.0f) {
                for (int c = 0; c < channels; ++c) {
                    if (out[c] != in[c]) std::memcpy(out[c] + from, in[c] + from, sizeof(float) * (to - from));
                    for (int i = from; i < to; ++i) frame_.out = (std::max)(frame_.out, std::abs(out[c][i]));
                }
            } else {
                for (int i = from; i < to; ++i) {
                    now_ += (target - now_) * smooth_;
                    if (std::abs(target - now_) < 1e-5f) now_ = target;
                    for (int c = 0; c < channels; ++c) {
                        const float y = in[c][i] * now_;
                        out[c][i] = y;
                        frame_.out = (std::max)(frame_.out, std::abs(y));
                    }
                }
            }
            filled_ += to - from;
            if (filled_ < step) continue;
            frame_.gain = now_;
            frame_.power = static_cast<float>(sum_ / filled_);
            history.push(frame_);
            frame_ = Frame{};
            filled_ = 0;
            sum_ = 0.0;
        }
    }

private:
    double rate_ = 48000.0;
    float smooth_ = 1.0f, now_ = 1.0f;
    bool fresh_ = true;
    Frame frame_{};  // まとめている途中の分
    int filled_ = 0;
    double sum_ = 0.0;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<GainDsp>(); }

}  // namespace dropa::fx::gain
