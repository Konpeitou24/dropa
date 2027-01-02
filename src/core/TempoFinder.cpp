#include "TempoFinder.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dropa {

namespace {

constexpr int kFrames = 200;  // 1秒を分ける数
constexpr double kSlowest = 70.0, kFastest = 190.0;

// 音が立ち上がる強さを、短い区切りごとに並べる。低い音(全体)と高い音(差分)の両方を見る
std::vector<float> onsets(const Sample& sample) {
    const std::size_t channels = sample.channels == 2 ? 2 : 1;
    const std::size_t hop = std::max(1, sample.rate / kFrames);
    const std::size_t count = std::min<std::size_t>(sample.data.size() / channels / hop, kFrames * 180);
    std::vector<float> out(count, 0.0f);
    float previous = 0.0f;
    double lastFull = 0.0, lastHigh = 0.0;
    for (std::size_t f = 0; f < count; ++f) {
        double full = 0.0, high = 0.0;
        for (std::size_t i = f * hop; i < (f + 1) * hop; ++i) {
            float v = sample.data[i * channels];
            if (channels == 2) v = (v + sample.data[i * channels + 1]) * 0.5f;
            full += v * v;
            high += (v - previous) * (v - previous);
            previous = v;
        }
        const double a = std::log(1e-4 + full / hop), b = std::log(1e-4 + high / hop);
        if (f) out[f] = static_cast<float>(std::max(0.0, a - lastFull) + std::max(0.0, b - lastHigh));
        lastFull = a, lastHigh = b;
    }
    return out;
}

double at(const std::vector<float>& x, double i) {
    const auto k = static_cast<std::size_t>(i);
    if (k + 1 >= x.size()) return 0.0;
    return x[k] + (x[k + 1] - x[k]) * (i - k);
}

}  // namespace

std::optional<TempoGuess> findTempo(const Sample& sample) {
    if (sample.rate <= 0) return std::nullopt;
    std::vector<float> x = onsets(sample);
    if (x.size() < kFrames * 4) return std::nullopt;
    double mean = 0.0, power = 0.0;
    for (float v : x) mean += v;
    mean /= x.size();
    std::vector<float> c(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) c[i] = static_cast<float>(x[i] - mean), power += c[i] * c[i];
    if (power <= 1e-6) return std::nullopt;

    // 1) ずらして重ねて、繰り返しの周期をおおまかに探す。よくある速さ(120前後)を少し優先する
    const auto same = [&](int lag) {
        double sum = 0.0;
        for (std::size_t i = lag; i < c.size(); ++i) sum += c[i] * c[i - lag];
        return sum / power * c.size() / (c.size() - lag);
    };
    int best = 0;
    double bestScore = 0.0, strength = 0.0;
    for (int lag = static_cast<int>(kFrames * 60 / kFastest); lag <= static_cast<int>(kFrames * 60 / kSlowest); ++lag) {
        const double near = std::max({same(lag - 1), same(lag), same(lag + 1)});
        const double octave = std::log2(kFrames * 60.0 / lag / 120.0);
        const double score = (near + 0.5 * same(lag * 2) + 0.25 * same(lag * 4)) * std::exp(-0.5 * octave * octave);
        if (score > bestScore) best = lag, bestScore = score, strength = near;
    }
    if (!best || strength < 0.08) return std::nullopt;

    // 2) 拍の位置に立ち上がりが一番よく乗る速さと頭の位置を、細かく探す
    const double rough = kFrames * 60.0 / best;
    double bpm = rough, phase = 0.0, top = -1.0;
    for (double tempo = rough * 0.97; tempo <= rough * 1.03; tempo += 0.01) {
        const double period = kFrames * 60.0 / tempo;
        for (double offset = 0.0; offset < period; offset += 1.0) {
            double sum = 0.0;
            int hits = 0;
            for (double i = offset; i + 1 < x.size(); i += period) sum += at(x, i), ++hits;
            if (hits && sum / hits > top) top = sum / hits, bpm = tempo, phase = offset;
        }
    }
    // 作った曲の多くは切りのよい速さなので、ごく近ければ寄せる
    if (std::abs(bpm - std::round(bpm)) < 0.15) bpm = std::round(bpm);
    return TempoGuess{std::round(bpm * 100.0) / 100.0, phase / kFrames};
}

}  // namespace dropa
