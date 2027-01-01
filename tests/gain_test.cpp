// Gain の音と状態。OS に依存しない
#include <cmath>
#include <cstdio>
#include <vector>

#include "../src/core/Effect.h"
#include "../src/effects/gain/GainParams.h"
#include "../src/plugin/Vst3Objects.h"

using namespace Steinberg;
namespace fx = dropa::fx;

const fx::EffectInfo& fx::effectInfo() {
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Gain", gain::kParams, gain::kCount, gain::makeDsp, nullptr};
    return info;
}

#define CHECK(x)                                                   \
    do {                                                           \
        if (!(x)) {                                                \
            std::printf("gain test failed: line %d\n", __LINE__);  \
            return 1;                                              \
        }                                                          \
    } while (false)

// value の位置で 4 サンプル通した左。最初の音量から鳴ることも確かめる
static std::vector<float> run(double value, bool bypass = false) {
    const auto dsp = fx::gain::makeDsp();
    dsp->prepare(48000, 2);
    std::vector<float> left{0.5f, -0.123456789f, 1.5f, 0.0f}, right(left);
    float* channels[2] = {left.data(), right.data()};
    const double values[2] = {value, bypass ? 1.0 : 0.0};
    fx::History history;
    dsp->process(channels, channels, 2, 4, values, history);
    return left == right ? left : std::vector<float>(4, -1.0f);
}

int main() {
    const std::vector<float> same{0.5f, -0.123456789f, 1.5f, 0.0f};
    CHECK(run(0.5) == same);         // 0 dB は一切変えない
    CHECK(run(1.0, true) == same);   // 切っている時も
    CHECK(std::fabs(run(0.625)[0] - 0.5f * 1.99526f) < 1e-4f);
    CHECK(std::fabs(run(0.375)[0] - 0.5f * 0.501187f) < 1e-4f);
    CHECK(run(1.0)[2] > 20.0f);  // 途中で削らない

    // 本体が作る状態を、そのまま読める
    fx::Effect* effect = new fx::Effect(fx::effectInfo());
    const auto plugin = dropa::gainPlugin(0.625);
    dropa::vst3::MemoryStream saved(*plugin.component);
    CHECK(effect->setState(&saved) == kResultOk);
    CHECK(std::fabs(effect->getParamNormalized(fx::gain::kGain) - 0.625) < 1e-12);
    CHECK(std::fabs(effect->normalizedParamToPlain(fx::gain::kGain, 0.625) - 6.0) < 1e-9);
    effect->release();
    std::printf("gain tests OK\n");
    return 0;
}
