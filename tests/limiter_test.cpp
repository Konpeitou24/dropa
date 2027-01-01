// リミッターの音の処理と、VST3 の土台の確認(OS に依存しない。g++ でも通る)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/core/TruePeak.h"
#include "../src/effects/limiter/Engine.h"
#include "../src/effects/limiter/LimiterParams.h"
#include "../src/effects/limiter/Loudness.h"
#include "../src/effects/limiter/OverCheck.h"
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

// リミッターとは別の、ずっと細かい方法(32倍・前後64点)でサンプルの間の一番大きい所を測る
static float measure(const std::vector<float>& x) {
    constexpr int kHalf = 64, kOver = 32;
    static std::vector<float> table;
    if (table.empty())
        for (int p = 0; p < kOver; ++p)
            for (int i = -kHalf + 1; i <= kHalf; ++i) {
                const double d = i - static_cast<double>(p) / kOver, pi = 3.141592653589793;
                const double sinc = d == 0.0 ? 1.0 : std::sin(pi * d) / (pi * d);
                table.push_back(static_cast<float>(sinc * (0.5 + 0.5 * std::cos(pi * d / (kHalf + 1)))));
            }
    float top = 0.0f;
    for (int n = kHalf; n + kHalf < static_cast<int>(x.size()); ++n)
        for (int p = 0; p < kOver; ++p) {
            float sum = 0.0f;
            for (int i = 0; i < 2 * kHalf; ++i) sum += table[p * 2 * kHalf + i] * x[n - kHalf + 1 + i];
            top = (std::max)(top, std::abs(sum));
        }
    return top;
}

// 極端な形の大きな音でも、サンプルの間を含めて天井を超えない
static void truePeakStaysUnder(bool automatic) {
    unsigned seed = 7;
    for (int shape = 0; shape < 5; ++shape) {
        dropa::Brickwall limiter;
        limiter.prepare(48000.0);
        std::vector<float> out;
        for (int i = 0; i < 24000; ++i) {
            const double t = i / 48000.0, pi = 3.141592653589793;
            const float burst = (i / 3000) % 3 == 0 ? 8.0f : 0.3f;
            const double wave = shape == 0   ? (std::sin(2 * pi * 997 * t) >= 0 ? 1.0 : -1.0)  // 矩形波
                                : shape == 1 ? std::sin(pi * i / 2 + pi / 4)                    // 山がサンプルの間
                                : shape == 2 ? std::sin(2 * pi * 20000 * t)
                                             : shape == 3 ? std::sin(2 * pi * 55 * t) + 0.5 * std::sin(2 * pi * 7000 * t)
                                             : noise(seed);  // 最高音域まで鳴るノイズ
            float frame[1] = {static_cast<float>(wave) * burst};
            limiter.process(frame, 1, 0.891f, 1.0, true, false, automatic);
            out.push_back(frame[0]);
        }
        const float top = measure(out);
        std::printf("shape %d true peak %.4f\n", shape, top);
        CHECK(top <= 0.891f);
    }
}

// 低い音を一番短い Release で抑えても、波の形が崩れない
static void lowNotesStayClean(double hz, bool automatic) {
    dropa::Brickwall limiter;
    limiter.prepare(48000.0);
    float low = 10.0f, high = 0.0f;
    for (int i = 0; i < 96000; ++i) {
        const float x = 3.0f * static_cast<float>(std::sin(2 * 3.141592653589793 * hz * i / 48000.0));
        float frame[1] = {x};
        const float gain = limiter.process(frame, 1, 0.891f, 1.0, true, false, automatic);
        if (i > 90000) {
            low = (std::min)(low, gain);
            high = (std::max)(high, gain);
        }
    }
    CHECK(high - low < 0.001f);  // 音量が波に合わせて揺れない = 歪まない
}

// 大きな音を length サンプル入れた後、0.3 秒でどこまで音量が戻るか
static float recovered(int length) {
    dropa::Brickwall limiter;
    limiter.prepare(48000.0);
    float gain = 1.0f;
    for (int i = 0; i < length + 14400; ++i) {
        float frame[1] = {(i < length ? 3.0f : 0.1f) * static_cast<float>(std::sin(i * 0.13))};
        gain = limiter.process(frame, 1, 0.891f, 100.0, false, false, true);
    }
    return gain;
}

// 自動の Release は、短い山の後はすぐ戻り、大きい音が続いた後はゆっくり戻る
static void autoFollowsMaterial() {
    const float afterHit = recovered(240), afterLoud = recovered(96000);
    std::printf("auto release: hit %.3f loud %.3f\n", afterHit, afterLoud);
    CHECK(afterHit > 0.95f);
    CHECK(afterLoud < 0.8f);
}

// 大きな音でも天井を超えない。True Peak が有効なら、サンプルの間もほぼ超えない
static void neverExceeds(double rate, bool truePeak) {
    dropa::Brickwall limiter;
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
    dropa::Brickwall limiter;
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

// どの倍率でも天井を超えず、遅れは同じで、小さい音は変わらない
static void oversampled() {
    for (int choice = 0; choice < dropa::Engine::kChoices; ++choice) {
        dropa::Engine engine;
        engine.prepare(48000.0);
        unsigned seed = 11;
        std::vector<float> out;
        for (int i = 0; i < 12000; ++i) {
            const float burst = (i / 3000) % 2 == 0 ? 6.0f : 0.2f;
            float frame[1] = {noise(seed) * burst};
            engine.process(frame, 1, 0.891f, 50.0, true, false, false, choice);
            out.push_back(frame[0]);
        }
        const float top = measure(out);
        std::printf("oversampling %d true peak %.4f\n", 1 << choice, top);
        CHECK(top <= 0.891f);
        CHECK(top > 0.7f);

        engine.reset();
        std::vector<float> in, quiet;
        for (int i = 0; i < 3000; ++i) {
            const float x = static_cast<float>(std::sin(i * 0.05)) * 0.25f;
            float frame[1] = {x};
            engine.process(frame, 1, 0.9f, 100.0, true, false, false, choice);
            in.push_back(x);
            quiet.push_back(frame[0]);
        }
        for (int i = 600; i < 3000; ++i) CHECK(std::abs(quiet[i] - in[i - engine.latency()]) < 0.002f);
    }
}

// 997Hz を両側に -23dBFS で入れると -23 LUFS。静かな所は全体の値に入れない
static void loudness() {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        dropa::LoudnessMeter meter;
        meter.prepare(rate);
        const auto play = [&](double seconds, double amp, int sides) {
            for (int i = 0; i < static_cast<int>(rate * seconds); ++i) {
                const float x = static_cast<float>(std::sin(i * 2 * 3.141592653589793 * 997.0 / rate) * amp);
                const float frame[2] = {x, sides == 2 ? x : 0.0f};
                meter.push(frame, 2);
            }
        };
        play(5.0, std::pow(10.0, -23.0 / 20.0), 2);
        std::printf("loudness %.0f: %.2f %.2f %.2f\n", rate, meter.momentary(), meter.shortTerm(), meter.integrated());
        CHECK(std::abs(meter.momentary() + 23.0f) < 0.1f);
        CHECK(std::abs(meter.shortTerm() + 23.0f) < 0.1f);
        CHECK(std::abs(meter.integrated() + 23.0f) < 0.1f);
        play(5.0, 0.0, 2);
        CHECK(meter.momentary() <= -99.0f);
        CHECK(std::abs(meter.integrated() + 23.0f) < 0.2f);
        meter.reset();
        CHECK(meter.integrated() <= -99.0f);
        play(5.0, 1.0, 1);
        CHECK(std::abs(meter.integrated() + 3.01f) < 0.05f);
    }
}

// ランプは、効いている間は点かず、素通しで超えると点く。天井を下げた直後も点かない
static void overLamp() {
    for (bool truePeak : {false, true})
        for (bool bypass : {false, true})
            for (int choice : {0, 2, 5}) {
                dropa::Engine engine;
                engine.prepare(48000.0);
                dropa::fx::limiter::OverCheck check;
                check.prepare(engine.latency());
                unsigned seed = 1;
                int overs = 0;
                for (int i = 0; i < 48000; ++i) {
                    float frame[2];
                    for (float& x : frame) {
                        seed = seed * 1103515245u + 12345u;
                        x = static_cast<float>((seed >> 16) & 0x7fff) / 8192.0f - 2.0f;
                    }
                    const float ceiling = i < 24000 ? 0.891f : 0.5f;
                    engine.process(frame, 2, ceiling, 100.0, truePeak, bypass, false, choice);
                    overs += check.push(frame, 2, ceiling, truePeak) ? 1 : 0;
                }
                if (overs && !bypass) std::printf("over: tp %d os %d count %d\n", truePeak, choice, overs);
                CHECK(bypass ? overs > 0 : overs == 0);
            }
}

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
    CHECK(processor->getLatencySamples() == 79 + 288 + (96 - 1 + 64));  // 32倍の遅れが一番長い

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
    // 遅れが 1 ブロックより長いので、もう 1 ブロック流して出てきた音を見る
    std::fill(left.begin(), left.end(), 2.0f);
    std::fill(right.begin(), right.end(), -2.0f);
    CHECK(processor->process(data) == kResultOk);
    for (float v : left) CHECK(std::abs(v) <= 0.8913f);
    CHECK(std::abs(left[511]) > 0.7f);  // 立ち上がりの山の分だけ少し下がる

    // Threshold を 6dB 下げると、小さい音は 6dB 大きく出る
    controller->setParamNormalized(fx::limiter::kThreshold, 17.0 / 24.0);
    CHECK(component->setActive(true) == kResultOk);
    for (int block = 0; block < 3; ++block) {
        std::fill(left.begin(), left.end(), 0.1f);
        std::fill(right.begin(), right.end(), 0.1f);
        CHECK(processor->process(data) == kResultOk);
    }
    CHECK(std::abs(left[511] - 0.1f * std::pow(10.0f, 6.0f / 20.0f)) < 0.002f);

    CHECK(controller->getParameterCount() == fx::limiter::kCount);
    CHECK(std::abs(controller->normalizedParamToPlain(fx::limiter::kCeiling, controller->getParamNormalized(fx::limiter::kCeiling)) + 1.0) < 1e-9);
    controller->setParamNormalized(fx::limiter::kThreshold, 0.5);
    Stream saved;
    CHECK(component->getState(&saved) == kResultOk);
    controller->setParamNormalized(fx::limiter::kThreshold, 0.0);
    CHECK(component->setState(&saved) == kResultOk);
    CHECK(controller->getParamNormalized(fx::limiter::kThreshold) == 0.5);
    Stream broken;
    broken.bytes = "nonsense";
    CHECK(component->setState(&broken) == kResultFalse);
    CHECK(controller->getParamNormalized(fx::limiter::kThreshold) == 0.5);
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
    for (bool automatic : {false, true}) {
        truePeakStaysUnder(automatic);
        for (double hz : {40.0, 55.0, 100.0}) lowNotesStayClean(hz, automatic);
    }
    autoFollowsMaterial();
    passesQuiet(false);
    passesQuiet(true);
    oversampled();
    loudness();
    overLamp();
    plugin();
    std::printf("limiter_test OK\n");
}
