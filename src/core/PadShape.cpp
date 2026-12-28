#include "PadShape.h"

#include "Drums.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace dropa::drums {

namespace {

// 共鳴器: 音の高さ 1 周期ぶん前の出力を、少し丸めて戻す。重ね合わせが効くので、パッドごとに掛けても同じ響きになる
void resonate(std::vector<float>& data, int channels, int rate, double send, const Resonator& values) {
    const auto [decay, body, tune] = values;
    const std::size_t delay = std::max<std::size_t>(2, static_cast<std::size_t>(rate / (55.0 * std::pow(2.0, tune * 4.0))));  // 55〜880Hz
    const double seconds = 0.05 * std::pow(50.0, decay);                                     // 余韻 0.05〜2.5 秒
    const double back = std::pow(0.001, delay / (seconds * rate));
    const double bright = 0.12 + 0.88 * body;                                                // 左は木のように丸く、右は金属のように明るい
    const std::size_t dry = data.size() / channels;
    const std::size_t length = dry + static_cast<std::size_t>(seconds * rate);
    data.resize(length * channels, 0.0f);
    std::vector<double> line(delay);
    for (int c = 0; c < channels; ++c) {
        std::fill(line.begin(), line.end(), 0.0);
        double held = 0.0;
        for (std::size_t i = 0; i < length; ++i) {
            float& sample = data[i * channels + c];
            const double echo = line[i % delay];
            held += (echo - held) * bright;
            line[i % delay] = sample + held * back;
            sample = static_cast<float>(std::clamp(sample + held * send * 0.6, -1.0, 1.0));
        }
    }
}

}  // namespace

SamplePtr shaped(const Sample& source, const PadKnobs& knobs, const Resonator& resonator) {
    const auto [level, pitch, attack, decay, release, send, amount, speed] = knobs;
    const int channels = std::max(1, source.channels);
    const std::size_t frames = source.data.size() / channels;
    const double step = std::pow(2.0, (pitch - 0.5) * 2.0);  // ±12 半音(読む速さを変える)
    // MOD: 音の高さを揺らす。AMOUNT で幅(最大 ±2 オクターブ)、RATE で速さ(1〜2000Hz。速いと金属のような音になる)
    std::vector<double> moved;  // 揺らす時の、1 粒ごとの読む位置
    if (amount > 0.001) {
        const double swing = amount * amount * 2.0;
        const double turn = 6.283185307179586 * std::pow(2000.0, speed) / source.rate;
        for (double at = 0.0; at < static_cast<double>(frames) && moved.size() < frames * 8; at += step * std::pow(2.0, swing * std::sin(turn * moved.size()))) {
            moved.push_back(at);
        }
    }
    const std::size_t whole = moved.empty() ? static_cast<std::size_t>(frames / step) : moved.size();
    // RELEASE: 余韻をどこで消すか。右いっぱいは最後まで
    const std::size_t length = release >= 0.999 ? whole : std::max<std::size_t>(1, static_cast<std::size_t>(whole * (0.04 + 0.96 * release * release)));
    const double tail = release >= 0.999 ? 0.0 : length * 0.35;  // 終わりの方を滑らかに消す
    auto out = std::make_shared<Sample>();
    out->id = source.id;
    out->name = source.name;
    out->rate = source.rate;
    out->channels = channels;
    out->data.resize(length * channels);

    const double gain = level * 2.0;                        // 真ん中でそのまま
    const double rise = attack * 0.2 * source.rate;         // 立ち上がり 0〜200ms
    // 右いっぱいはそのまま。左へ回すほど早く消える(時定数 10ms〜2s)
    const double fall = decay >= 0.999 ? 0.0 : 1.0 / (0.01 * std::pow(200.0, decay) * source.rate);

    for (int c = 0; c < channels; ++c) {
        for (std::size_t i = 0; i < length; ++i) {
            const double at = moved.empty() ? i * step : moved[i];
            const std::size_t a = static_cast<std::size_t>(at);
            const std::size_t b = std::min(a + 1, frames - 1);
            const double t = at - a;
            double v = source.data[a * channels + c] * (1.0 - t) + source.data[b * channels + c] * t;
            double envelope = gain;
            if (i < rise) envelope *= i / rise;
            if (fall > 0.0) envelope *= std::exp(-fall * i);
            if (length - i < tail) envelope *= (length - i) / tail;
            out->data[i * channels + c] = static_cast<float>(std::clamp(v * envelope, -1.0, 1.0));
        }
    }
    if (send > 0.001) resonate(out->data, channels, out->rate, send, resonator);
    return out;
}

namespace {

// 音量と左右を掛ける。真ん中は元のまま、寄せた反対側だけが小さくなる
SamplePtr placed(const SamplePtr& source, const PadMix& mix) {
    static std::map<std::tuple<SamplePtr, double, double>, SamplePtr> made;
    const auto key = std::make_tuple(source, mix.volume, mix.pan);
    if (const auto found = made.find(key); found != made.end()) return found->second;
    if (made.size() >= 128) made.clear();
    const std::size_t channels = source->channels == 2 ? 2 : 1;
    const float left = static_cast<float>(mix.volume * std::min(1.0, 1.0 - mix.pan));
    const float right = static_cast<float>(mix.volume * std::min(1.0, 1.0 + mix.pan));
    auto out = std::make_shared<Sample>();
    out->id = source->id;
    out->name = source->name;
    out->rate = source->rate;
    out->channels = 2;
    const std::size_t frames = source->data.size() / channels;
    out->data.resize(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        out->data[i * 2] = source->data[i * channels] * left;
        out->data[i * 2 + 1] = source->data[i * channels + channels - 1] * right;
    }
    return made[key] = out;
}

// つまみだけを掛けた音
SamplePtr turned(const Track& track, int pitch) {
    const auto loaded = track.pads.find(pitch);
    const SamplePtr source = loaded != track.pads.end() ? loaded->second : builtin(pitch);
    const auto knobs = track.padKnobs.find(pitch);
    if (!source || knobs == track.padKnobs.end()) return source;

    // 同じ音と同じつまみは作り直さない。元の音も持っておくので、番地が別の音に使い回されない
    static std::map<std::tuple<SamplePtr, PadKnobs, Resonator>, SamplePtr> made;
    // 送っていないパッドは、共鳴器を回しても作り直さない
    const Resonator resonator = knobs->second[5] > 0.001 ? track.resonator : kFlatResonator;
    const auto key = std::make_tuple(source, knobs->second, resonator);
    if (const auto found = made.find(key); found != made.end()) return found->second;
    if (made.size() >= 128) made.clear();
    return made[key] = shaped(*source, knobs->second, resonator);
}

}  // namespace

SamplePtr padSound(const Track& track, int pitch) {
    const SamplePtr sound = turned(track, pitch);
    const auto mix = track.padMix.find(pitch);
    return sound && mix != track.padMix.end() ? placed(sound, mix->second) : sound;
}

std::vector<float> peaks(const Sample& sample, int columns) {
    std::vector<float> result(static_cast<std::size_t>(columns) * 2, 0.0f);
    const int channels = std::max(1, sample.channels);
    const std::size_t frames = sample.data.size() / channels;
    for (std::size_t i = 0; i < frames; ++i) {
        const std::size_t column = i * columns / frames;
        float v = sample.data[i * channels];
        if (channels == 2 && std::abs(sample.data[i * 2 + 1]) > std::abs(v)) v = sample.data[i * 2 + 1];  // 右へ寄せた音も波形が出る
        result[column * 2] = std::min(result[column * 2], v);
        result[column * 2 + 1] = std::max(result[column * 2 + 1], v);
    }
    return result;
}

}  // namespace dropa::drums
