#include "Effects.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {

// 音量を上げ下げするだけ。内部は float のまま掛けるので、途中で削れない。
// 0 dB の時は何もしない(元の値がそのまま通る)
class Gain : public EffectUnit {
public:
    void prepare(double sampleRate) override {
        step_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * sampleRate)));  // 急に変えるとプツッと言う
        now_ = -1.0f;
    }
    void process(const std::array<double, 4>& values, double, float* left, float* right, int frames) noexcept override {
        const float target = static_cast<float>(std::pow(10.0, gainDb(values[0]) / 20.0));
        if (now_ < 0.0f) now_ = target;  // 鳴り始めは、すぐに合わせる
        if (now_ == 1.0f && target == 1.0f) return;
        for (int i = 0; i < frames; ++i) {
            now_ += (target - now_) * step_;
            if (std::abs(target - now_) < 1e-5f) now_ = target;
            left[i] *= now_;
            right[i] *= now_;
        }
    }

private:
    float step_ = 1.0f, now_ = -1.0f;
};

}  // namespace

std::unique_ptr<EffectUnit> makeEffect(const std::string& type, double sampleRate) {
    std::unique_ptr<EffectUnit> unit;
    if (type == "gain") unit = std::make_unique<Gain>();
    if (unit) unit->prepare(sampleRate);
    return unit;
}

}  // namespace dropa
