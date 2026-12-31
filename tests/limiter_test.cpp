// リミッターの音の処理と、VST3 の土台の確認(OS に依存しない。g++ でも通る)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/effects/limiter/Limiter.h"
#include "../src/effects/limiter/LimiterParams.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/vstspeaker.h"

using namespace Steinberg;
namespace fx = dropa::fx;

extern "C" IPluginFactory* PLUGIN_API GetPluginFactory();

#define CHECK(x)                                                   \
    do {                                                           \
        if (!(x)) {                                                \
            std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); \
            std::exit(1);                                          \
        }                                                          \
    } while (false)

const fx::EffectInfo& fx::effectInfo() {
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Limiter Test", limiter::kParams, limiter::kCount, limiter::makeDsp, nullptr};
    return info;
}

static float noise(unsigned& seed) {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
}

// 大きな音でも天井を超えない。True Peak が有効なら、サンプルの間もほぼ超えない
static void neverExceeds(double rate, bool truePeak) {
    dropa::Limiter limiter;
    limiter.prepare(rate);
    dropa::TruePeak meter;
    const float ceiling = 0.891f;
    unsigned seed = 7;
    float top = 0.0f, between = 0.0f;
    for (int i = 0; i < 200000; ++i) {
        const float burst = (i / 3000) % 3 == 0 ? 6.0f : 0.3f;
        const float sine = static_cast<float>(std::sin(i * 3.14159265 * 0.5 + 0.7854));  // 山がサンプルの間に来る
        float frame[2] = {(i % 40000 < 20000 ? noise(seed) : sine) * burst, noise(seed) * 0.5f};
        limiter.process(frame, 2, ceiling, 50.0, truePeak, false);
        top = (std::max)({top, std::abs(frame[0]), std::abs(frame[1])});
        between = (std::max)(between, meter.push(frame[0]));
    }
    CHECK(top <= ceiling);
    CHECK((truePeak ? between : top) > ceiling * 0.9f);  // 下げすぎない
    if (truePeak) CHECK(between <= ceiling * 1.06f);  // +0.5dB 以内
}

// 天井より小さい音は、遅れるだけで変わらない。バイパスでも同じ遅れ
static void passesQuiet(bool bypass) {
    dropa::Limiter limiter;
    limiter.prepare(48000.0);
    std::vector<float> in, out;
    for (int i = 0; i < 4000; ++i) {
        const float x = static_cast<float>(std::sin(i * 0.05)) * (bypass ? 2.0f : 0.25f);
        float frame[1] = {x};
        limiter.process(frame, 1, 0.9f, 100.0, true, bypass);
        in.push_back(x);
        out.push_back(frame[0]);
    }
    for (int i = limiter.latency(); i < 4000; ++i) CHECK(std::abs(out[i] - in[i - limiter.latency()]) < 1e-6f);
}

class Stream : public IBStream {
public:
    std::string bytes;
    std::size_t at = 0;
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API read(void* b, int32 n, int32* done) override {
        const int32 m = static_cast<int32>((std::min)(static_cast<std::size_t>(n), bytes.size() - at));
        std::memcpy(b, bytes.data() + at, m);
        at += m;
        if (done) *done = m;
        return kResultOk;
    }
    tresult PLUGIN_API write(void* b, int32 n, int32* done) override {
        bytes.append(static_cast<const char*>(b), n);
        if (done) *done = n;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64, int32, int64*) override { return kNotImplemented; }
    tresult PLUGIN_API tell(int64*) override { return kNotImplemented; }
};

static void plugin() {
    IPluginFactory* factory = GetPluginFactory();
    PClassInfo info;
    CHECK(factory->countClasses() == 1 && factory->getClassInfo(0, &info) == kResultOk);
    Vst::IComponent* component = nullptr;
    CHECK(factory->createInstance(info.cid, reinterpret_cast<FIDString>(Vst::IComponent::iid.toTUID()), reinterpret_cast<void**>(&component)) == kResultOk);
    Vst::IAudioProcessor* processor = nullptr;
    Vst::IEditController* controller = nullptr;
    CHECK(component->queryInterface(Vst::IAudioProcessor::iid, reinterpret_cast<void**>(&processor)) == kResultOk);
    CHECK(component->queryInterface(Vst::IEditController::iid, reinterpret_cast<void**>(&controller)) == kResultOk);
    CHECK(component->initialize(nullptr) == kResultOk);
    Vst::SpeakerArrangement stereo = Vst::SpeakerArr::kStereo;
    CHECK(processor->setBusArrangements(&stereo, 1, &stereo, 1) == kResultTrue);
    Vst::ProcessSetup setup{Vst::kRealtime, Vst::kSample32, 512, 96000.0};
    CHECK(processor->setupProcessing(setup) == kResultOk);
    CHECK(component->setActive(true) == kResultOk);
    CHECK(processor->getLatencySamples() == 288 - 1 + 6);

    // 同じ場所に書き戻すホストでも動く
    std::vector<float> left(512, 2.0f), right(512, -2.0f);
    float* channels[2] = {left.data(), right.data()};
    Vst::AudioBusBuffers in, out;
    in.numChannels = out.numChannels = 2;
    in.channelBuffers32 = out.channelBuffers32 = channels;
    Vst::ProcessData data;
    data.numSamples = 512;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;
    CHECK(processor->process(data) == kResultOk);
    for (float v : left) CHECK(std::abs(v) <= 0.8913f);
    CHECK(std::abs(left[511]) > 0.7f);  // 立ち上がりの山の分だけ少し下がる

    CHECK(controller->getParameterCount() == fx::limiter::kCount);
    CHECK(std::abs(controller->normalizedParamToPlain(fx::limiter::kCeiling, controller->getParamNormalized(fx::limiter::kCeiling)) + 1.0) < 1e-9);
    controller->setParamNormalized(fx::limiter::kGain, 0.5);
    Stream saved;
    CHECK(component->getState(&saved) == kResultOk);
    controller->setParamNormalized(fx::limiter::kGain, 0.0);
    CHECK(component->setState(&saved) == kResultOk);
    CHECK(controller->getParamNormalized(fx::limiter::kGain) == 0.5);
    Stream broken;
    broken.bytes = "nonsense";
    CHECK(component->setState(&broken) == kResultFalse);
    CHECK(controller->getParamNormalized(fx::limiter::kGain) == 0.5);
    CHECK(controller->createView(Vst::ViewType::kEditor) == nullptr);
    component->setActive(false);
    component->terminate();
    controller->release();
    processor->release();
    CHECK(component->release() == 0);
}

int main() {
    for (double rate : {44100.0, 48000.0, 192000.0})
        for (bool truePeak : {false, true}) neverExceeds(rate, truePeak);
    passesQuiet(false);
    passesQuiet(true);
    plugin();
    std::printf("limiter_test OK\n");
}
