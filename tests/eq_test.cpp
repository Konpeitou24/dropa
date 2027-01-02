// Dropa EQ の音の処理を確かめる。OS に依存しない
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

#include "../src/effects/eq/EqFilter.h"
#include "pluginterfaces/base/ipluginbase.h"

namespace fx = dropa::fx;
namespace eq = dropa::fx::eq;

static int failed = 0;
#define CHECK(x)                                                      \
    do {                                                              \
        if (!(x)) {                                                   \
            std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); \
            ++failed;                                                 \
        }                                                             \
    } while (false)

const fx::EffectInfo& fx::effectInfo() {
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Test", eq::params(), eq::kCount, eq::makeDsp, nullptr, "Fx|EQ"};
    return info;
}

constexpr double kPi = 3.141592653589793, kRate = 48000.0;

struct Values {
    double v[eq::kCount];
    Values() {
        for (int i = 0; i < eq::kCount; ++i) v[i] = eq::params()[i].initial;
    }
    void band(int n, int type, double hz, double db, double q, int channel = eq::kStereo) {
        v[eq::id(n, eq::kOn)] = 1.0;
        v[eq::id(n, eq::kType)] = eq::typeValue(type);
        v[eq::id(n, eq::kChannel)] = eq::channelValue(channel);
        v[eq::id(n, eq::kFreq)] = eq::freqValue(hz);
        v[eq::id(n, eq::kGain)] = eq::gainValue(db);
        v[eq::id(n, eq::kQ)] = eq::qValue(q);
    }
};

// 正弦波を通した後の大きさ(dB)。right は左に対する右の倍率
static double gainAt(const Values& values, double hz, double right = 1.0, int side = 0) {
    const auto dsp = eq::makeDsp();
    dsp->prepare(kRate, 2);
    fx::History history;
    const int length = 48000;
    std::vector<float> l(length), r(length);
    for (int i = 0; i < length; ++i) {
        l[i] = static_cast<float>(0.1 * std::sin(i * 2 * kPi * hz / kRate));
        r[i] = static_cast<float>(l[i] * right);
    }
    float* channels[2] = {l.data(), r.data()};
    dsp->process(channels, channels, 2, length, values.v, history);
    double sum = 0.0;
    for (int i = length / 2; i < length; ++i) sum += static_cast<double>(channels[side][i]) * channels[side][i];
    return 20.0 * std::log10(std::sqrt(sum / (length / 2)) / (0.1 / std::sqrt(2.0)) + 1e-12);
}

int main() {
    {
        Values v;
        CHECK(std::abs(gainAt(v, 1000.0)) < 0.001);  // 何も置いていなければそのまま
        v.band(0, eq::kBell, 1000.0, 9.0, 2.0);
        CHECK(std::abs(gainAt(v, 1000.0) - 9.0) < 0.05);
        CHECK(std::abs(gainAt(v, 60.0)) < 0.1);
        v.v[eq::kBypass] = 1.0;
        CHECK(std::abs(gainAt(v, 1000.0)) < 0.001);
    }
    {
        // カットの切れ方。1kHz で低い方を切る
        Values v;
        v.band(0, eq::kLowCut, 1000.0, 0.0, 4.0);
        CHECK(gainAt(v, 1000.0) > 11.0);  // アナログ風は山が出る
        const auto at = [&v](int slope, double hz) {
            v.v[eq::kSlope] = eq::slopeValue(slope);
            return gainAt(v, hz);
        };
        for (int slope : {eq::kDb12, eq::kDb24, eq::kDb48}) CHECK(std::abs(at(slope, 1000.0) + 3.01) < 0.05);
        CHECK(std::abs(at(eq::kDb12, 250.0) + 24.0) < 1.0);
        CHECK(std::abs(at(eq::kDb24, 250.0) + 48.0) < 1.5);
        CHECK(at(eq::kDb48, 250.0) < -90.0);
        CHECK(std::abs(at(eq::kBrick, 1020.0)) < 0.15);  // すぐ上は通り
        CHECK(at(eq::kBrick, 920.0) < -55.0);            // すぐ下は切れる
        CHECK(at(eq::kBrick, 100.0) < -55.0);
        for (double hz : {1100.0, 2000.0, 8000.0}) CHECK(std::abs(at(eq::kBrick, hz)) < 0.15);
        v.band(0, eq::kHighCut, 5000.0, 0.0, 0.7);
        CHECK(std::abs(at(eq::kBrick, 4000.0)) < 0.15);
        CHECK(at(eq::kBrick, 5600.0) < -55.0);
    }
    {
        // オーバーサンプリング。何も置かなければ高い音まで平らで、高い所の形はアナログに近づく
        Values v;
        for (int stages = 0; stages < eq::kOversamples; ++stages) {
            v.v[eq::kOversample] = eq::stagesValue(stages);
            for (double hz : {100.0, 10000.0, 20000.0}) CHECK(std::abs(gainAt(v, hz)) < 0.02);
        }
        v.band(0, eq::kBell, 14000.0, 12.0, 1.0);
        const double a = std::pow(10.0, 12.0 / 40.0), x = 19000.0 / 14000.0;
        const std::complex<double> s(0.0, x);
        const double analog = 20.0 * std::log10(std::abs((s * s + s * a + 1.0) / (s * s + s / a + 1.0)));
        double error[eq::kOversamples];
        for (int stages = 0; stages < eq::kOversamples; ++stages) {
            v.v[eq::kOversample] = eq::stagesValue(stages);
            error[stages] = std::abs(gainAt(v, 19000.0) - analog);
        }
        std::printf("error at 19kHz %.2f %.2f %.2f %.2f dB\n", error[0], error[1], error[2], error[3]);
        CHECK(error[1] < error[0] * 0.5 && error[2] < error[1] && error[3] < 0.3);
    }
    {
        // OVER ランプ。0dB を超えた時だけ数える
        const auto overs = [](float level, double outputDb) {
            const auto dsp = eq::makeDsp();
            dsp->prepare(kRate, 2);
            fx::History history;
            Values v;
            v.v[eq::kOutput] = eq::gainValue(outputDb);
            std::vector<float> x(4800), y(4800);
            for (int i = 0; i < 4800; ++i) x[i] = y[i] = static_cast<float>(level * std::sin(i * 2 * kPi * 997.0 / kRate));
            float* channels[2] = {x.data(), y.data()};
            dsp->process(channels, channels, 2, 4800, v.v, history);
            return history.overs();
        };
        CHECK(overs(0.9f, 0.0) == 0);
        CHECK(overs(0.9f, 3.0) > 0);
    }
    {
        Values v;
        v.band(3, eq::kLowShelf, 300.0, -6.0, 0.707);
        CHECK(std::abs(gainAt(v, 30.0) + 6.0) < 0.1);
        CHECK(std::abs(gainAt(v, 8000.0)) < 0.1);
        v.band(3, eq::kHighShelf, 3000.0, 6.0, 0.707);
        CHECK(std::abs(gainAt(v, 18000.0) - 6.0) < 0.15);
        v.band(3, eq::kLowCut, 200.0, 0.0, 0.707);
        CHECK(gainAt(v, 30.0) < -30.0);
        v.band(3, eq::kHighCut, 2000.0, 0.0, 0.707);
        CHECK(gainAt(v, 16000.0) < -30.0);
        v.band(3, eq::kNotch, 1000.0, 0.0, 4.0);
        CHECK(gainAt(v, 1000.0) < -40.0);
    }
    // 画面の線(式)と実際の音が一致する
    for (int type = 0; type < eq::kTypes; ++type) {
        Values v;
        v.band(23, type, 2500.0, 7.0, 1.4);
        const auto c = eq::design(type, 2500.0, 7.0, 1.4, kRate * 2);  // 初期値は2倍
        for (double hz : {100.0, 1700.0, 4000.0, 12000.0})
            CHECK(std::abs(gainAt(v, hz) - 20.0 * std::log10(eq::magnitude(c, hz, kRate * 2))) < 0.05);
    }
    // Mid は左右で逆の音に触れず、Side は同じ音に触れない。L と R は片側だけ
    {
        Values v;
        v.band(0, eq::kBell, 1000.0, 12.0, 1.0, eq::kMid);
        CHECK(std::abs(gainAt(v, 1000.0, -1.0)) < 0.001);
        CHECK(std::abs(gainAt(v, 1000.0, 1.0) - 12.0) < 0.05);
        v.band(0, eq::kBell, 1000.0, 12.0, 1.0, eq::kSide);
        CHECK(std::abs(gainAt(v, 1000.0, 1.0)) < 0.001);
        CHECK(std::abs(gainAt(v, 1000.0, -1.0) - 12.0) < 0.05);
        v.band(0, eq::kBell, 1000.0, 12.0, 1.0, eq::kLeft);
        CHECK(std::abs(gainAt(v, 1000.0, 1.0, 1)) < 0.001);
        CHECK(std::abs(gainAt(v, 1000.0, 1.0, 0) - 12.0) < 0.05);
    }
    // つまみを激しく動かしても、暴れたり壊れたりしない。保存して読み戻せる
    {
        auto* effect = new fx::Effect(fx::effectInfo());
        std::vector<float> l(64), r(64);
        float* channels[2] = {l.data(), r.data()};
        Steinberg::Vst::AudioBusBuffers in, out;
        in.numChannels = out.numChannels = 2;
        in.channelBuffers32 = out.channelBuffers32 = channels;
        Steinberg::Vst::ProcessData data;
        data.numSamples = 64;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &in;
        data.outputs = &out;
        unsigned seed = 7;
        const auto random = [&seed] {
            seed = seed * 1103515245u + 12345u;
            return ((seed >> 16) & 0x7fff) / 32767.0;
        };
        float most = 0.0f;
        for (int block = 0; block < 4000; ++block) {
            for (int i = 0; i < 20; ++i) effect->setParamNormalized(static_cast<unsigned>(random() * (eq::kCount - 1)), random());
            for (int i = 0; i < 64; ++i) l[i] = r[i] = static_cast<float>(random() * 0.02 - 0.01);
            effect->process(data);
            for (float x : l) most = (std::max)(most, std::abs(x));
        }
        CHECK(std::isfinite(most) && most < 100.0f);
        std::printf("peak while sweeping %.3f\n", most);
        CHECK(effect->getParameterCount() == eq::kCount);
        effect->release();
    }
    std::printf(failed ? "eq_test FAILED\n" : "eq_test OK\n");
    return failed ? 1 : 0;
}
