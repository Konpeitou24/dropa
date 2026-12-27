#include "PadShape.h"

#include "Drums.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace dropa::drums {

SamplePtr shaped(const Sample& source, const PadKnobs& knobs) {
    const auto [level, pitch, attack, decay, release, body] = knobs;
    const int channels = std::max(1, source.channels);
    const std::size_t frames = source.data.size() / channels;
    const double step = std::pow(2.0, (pitch - 0.5) * 2.0);  // ±12 半音(読む速さを変える)
    const std::size_t whole = static_cast<std::size_t>(frames / step);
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
    const double low = 1.0 - std::exp(-2.0 * 3.14159265358979 * 220.0 / source.rate);
    const double boost = (body - 0.5) * 2.0;                // 低い胴鳴りを足す・引く

    for (int c = 0; c < channels; ++c) {
        double held = 0.0;
        for (std::size_t i = 0; i < length; ++i) {
            const double at = i * step;
            const std::size_t a = static_cast<std::size_t>(at);
            const std::size_t b = std::min(a + 1, frames - 1);
            const double t = at - a;
            double v = source.data[a * channels + c] * (1.0 - t) + source.data[b * channels + c] * t;
            held += (v - held) * low;
            v += held * boost * (boost > 0.0 ? 1.5 : 1.0);
            double envelope = gain;
            if (i < rise) envelope *= i / rise;
            if (fall > 0.0) envelope *= std::exp(-fall * i);
            if (length - i < tail) envelope *= (length - i) / tail;
            out->data[i * channels + c] = static_cast<float>(std::clamp(v * envelope, -1.0, 1.0));
        }
    }
    return out;
}

SamplePtr padSound(const Track& track, int pitch) {
    const auto loaded = track.pads.find(pitch);
    const SamplePtr source = loaded != track.pads.end() ? loaded->second : builtin(pitch);
    const auto knobs = track.padKnobs.find(pitch);
    if (!source || knobs == track.padKnobs.end()) return source;

    // 同じ音と同じつまみは作り直さない。元の音も持っておくので、番地が別の音に使い回されない
    static std::map<std::pair<SamplePtr, PadKnobs>, SamplePtr> made;
    const auto key = std::make_pair(source, knobs->second);
    if (const auto found = made.find(key); found != made.end()) return found->second;
    if (made.size() >= 128) made.clear();
    return made[key] = shaped(*source, knobs->second);
}

std::vector<float> peaks(const Sample& sample, int columns) {
    std::vector<float> result(static_cast<std::size_t>(columns) * 2, 0.0f);
    const int channels = std::max(1, sample.channels);
    const std::size_t frames = sample.data.size() / channels;
    for (std::size_t i = 0; i < frames; ++i) {
        const std::size_t column = i * columns / frames;
        const float v = sample.data[i * channels];
        result[column * 2] = std::min(result[column * 2], v);
        result[column * 2 + 1] = std::max(result[column * 2 + 1], v);
    }
    return result;
}

}  // namespace dropa::drums
