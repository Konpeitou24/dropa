// Gain の音と状態。OS に依存しない
#include <cmath>
#include <cstdio>
#include <vector>

#include "../src/core/Effect.h"
#include "../src/effects/gain/GainAuto.h"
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

// 大きさ amp の正弦波を、block サンプルずつ通して聞かせた時に決まる dB
static double heard(float amp, int block) {
    const auto dsp = fx::gain::makeDsp();
    dsp->prepare(48000, 2);
    fx::History history;
    fx::gain::AutoLevel level;
    std::vector<float> left(block), right(block);
    float* channels[2] = {left.data(), right.data()};
    const double values[2] = {0.5, 0.0};
    unsigned seen = 0;
    for (long at = 0; !level.done() && at < 48000 * 10; at += block) {
        for (int i = 0; i < block; ++i) left[i] = right[i] = amp * static_cast<float>(std::sin((at + i) * 0.1308996939));
        dsp->process(channels, channels, 2, block, values, history);
        while (seen != history.count()) level.add(history.at(seen++));
    }
    return level.done() ? fx::gain::gainDb(level.value()) : 999.0;
}

int main() {
    CHECK(std::fabs(heard(0.5f, 64) - (-9.0)) < 0.11);    // RMS -9.0 dB を -18 dB へ
    CHECK(std::fabs(heard(0.05f, 2048) - 11.0) < 0.11);  // 小さい音は上げる
    CHECK(std::fabs(heard(0.0005f, 512) - 999.0) < 1e-9);  // 無音のうちは決めない
    fx::gain::AutoLevel spiky;  // 山が高い音は、-6 dB を超えない所まで
    for (int i = 0; i < 300; ++i) spiky.add({0.5f, 0.0f, 1.0f, 0.0001f});
    CHECK(std::fabs(fx::gain::gainDb(spiky.value())) < 0.11);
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
