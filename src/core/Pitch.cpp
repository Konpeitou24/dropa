#include "Pitch.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {

std::vector<float> mono(const Sample& sample) {
    const int channels = sample.channels == 2 ? 2 : 1;
    std::vector<float> out(sample.data.size() / channels);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) sum += sample.data[i * channels + c];
        out[i] = sum / channels;
    }
    return out;
}

// 1コマの高さ(YIN 法)。声でなければ 0
float detect(const float* x, int window, int shortest, int longest, double rate, std::vector<float>& diff) {
    double energy = 0.0;
    for (int i = 0; i < window; ++i) energy += x[i] * x[i];
    if (energy / window < 1e-4) return 0.0f;
    double total = 0.0;
    diff[0] = 1.0f;
    for (int lag = 1; lag <= longest; ++lag) {
        float sum = 0.0f;
        for (int i = 0; i < window; ++i) {
            const float d = x[i] - x[i + lag];
            sum += d * d;
        }
        total += sum;
        diff[lag] = total > 0.0 ? static_cast<float>(sum * lag / total) : 1.0f;
    }
    for (int lag = shortest; lag < longest; ++lag) {
        if (diff[lag] >= 0.15f) continue;
        while (lag + 1 < longest && diff[lag + 1] < diff[lag]) ++lag;
        const double a = diff[lag - 1], b = diff[lag], c = diff[lag + 1], bend = a - 2.0 * b + c;
        const double exact = lag + (bend > 0.0 ? 0.5 * (a - c) / bend : 0.0);
        return static_cast<float>(69.0 + 12.0 * std::log2(rate / exact / 440.0));
    }
    return 0.0f;
}

float median(std::vector<float> values) {
    std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
    return values[values.size() / 2];
}

// 声が続く所を、音の切り替わりで塊に分ける
std::vector<PitchNote> split(const std::vector<float>& pitch) {
    constexpr int kShortest = 6, kSettle = 4;  // コマ
    constexpr float kJump = 0.8f;              // 半音
    std::vector<PitchNote> notes;
    const int count = static_cast<int>(pitch.size());
    for (int from = 0; from < count;) {
        if (pitch[from] <= 0.0f) { ++from; continue; }
        std::vector<float> run{pitch[from]};
        float center = pitch[from];
        int to = from + 1, away = 0;
        for (; to < count && pitch[to] > 0.0f && away < kSettle; ++to) {
            if (std::abs(pitch[to] - center) > kJump) { ++away; continue; }
            away = 0;
            run.push_back(pitch[to]);
            center += (pitch[to] - center) / std::min<int>(static_cast<int>(run.size()), 12);
        }
        to -= away;
        if (to - from >= kShortest) notes.push_back({from, to, median(run)});
        from = to;
    }
    return notes;
}

}  // namespace

PitchTrack analyzePitch(const Sample& sample) {
    PitchTrack track;
    if (sample.rate <= 0) return track;
    // 高さを測るだけなので、12kHz 前後に間引いて速くする
    const std::vector<float> full = mono(sample);
    const int step = std::max(1, sample.rate / 12000);
    const double rate = static_cast<double>(sample.rate) / step;
    std::vector<float> low(full.size() / step);
    for (std::size_t i = 0; i < low.size(); ++i) {
        float sum = 0.0f;
        for (int k = 0; k < step; ++k) sum += full[i * step + k];
        low[i] = sum / step;
    }
    const int window = static_cast<int>(rate * 0.03), shortest = static_cast<int>(rate / 1000.0), longest = static_cast<int>(rate / 60.0);
    std::vector<float> diff(longest + 1);
    const int frames = static_cast<int>(full.size() / (sample.rate * PitchTrack::kHop));
    track.pitch.assign(frames, 0.0f);
    for (int f = 0; f < frames; ++f) {
        const long long at = static_cast<long long>((f + 0.5) * PitchTrack::kHop * rate) - (window + longest) / 2;
        const long long start = std::max<long long>(0, at);
        if (start + window + longest + 1 > static_cast<long long>(low.size())) continue;
        track.pitch[f] = detect(low.data() + start, window, shortest, longest, rate, diff);
    }
    track.notes = split(track.pitch);
    return track;
}

float targetPitch(float pitch, int key) {
    const float near = std::round(pitch);
    if (std::abs(pitch - near) <= 0.3f) return near;
    // 主音から見た度数。♭2 と ♭6 だけ外す(♭3・♭5・♭7 はブルーノート)
    static constexpr bool kAllowed[12] = {true, false, true, true, true, true, true, true, false, true, true, true};
    float best = near, gap = 99.0f;
    for (int n = static_cast<int>(near) - 2; n <= static_cast<int>(near) + 2; ++n) {
        if (kAllowed[((n - key) % 12 + 12) % 12] && std::abs(pitch - n) < gap) {
            best = static_cast<float>(n);
            gap = std::abs(pitch - n);
        }
    }
    return best;
}

float tunedCenter(const PitchNote& note, const Tune& tune) {
    const float moved = note.center + tune.shift;
    return moved + (targetPitch(moved, tune.key) - moved) * tune.correct;
}

namespace {

// 塊の中の、中心からのずれ。smooth で、細かい震えと出入りの跳ねを取る(ui/tune.js と同じ式)
std::vector<float> shapeOf(const PitchTrack& track, const PitchNote& note, float smooth) {
    std::vector<float> raw(note.to - note.from, 0.0f);
    for (int f = note.from; f < note.to; ++f) {
        const float p = track.pitch[f];
        if (p > 0.0f && std::abs(p - note.center) < 3.0f) raw[f - note.from] = p - note.center;
    }
    std::vector<float> out = raw;
    const int size = static_cast<int>(raw.size());
    for (int i = 0; i < size && smooth > 0.0f; ++i) {
        float sum = 0.0f;
        int count = 0;
        for (int k = std::max(0, i - 3); k <= std::min(size - 1, i + 3); ++k, ++count) sum += raw[k];
        const float inside = std::min(1.0f, std::min(i, size - 1 - i) / 15.0f);
        out[i] = raw[i] + (sum / count * inside - raw[i]) * smooth;
    }
    return out;
}

// 波の山に沿った印を、1周期ごとに置く
std::vector<long long> marksIn(const std::vector<float>& x, long long from, long long to, const std::vector<double>& periods, double hop) {
    const auto periodAt = [&](long long at) {
        return periods[std::min<std::size_t>(periods.size() - 1, static_cast<std::size_t>(at / hop))];
    };
    const auto peak = [&](long long a, long long b) {
        a = std::max(a, from);
        b = std::min(b, to);
        return a < b ? std::max_element(x.begin() + a, x.begin() + b) - x.begin() : a;
    };
    std::vector<long long> marks{peak(from, from + static_cast<long long>(periodAt(from)) + 1)};
    for (;;) {
        const double period = periodAt(marks.back());
        const long long guess = marks.back() + static_cast<long long>(period);
        if (guess >= to) break;
        const long long reach = static_cast<long long>(period * 0.2);
        marks.push_back(std::max(marks.back() + 1, static_cast<long long>(peak(guess - reach, guess + reach + 1))));
    }
    return marks;
}

}  // namespace

// 塊ごとに PSOLA(波を1周期ずつ切って、間隔を変えて重ね直す)。声色と長さは変わらない
std::vector<float> retune(const Sample& sample, const PitchTrack& track, const std::vector<Tune>& tunes) {
    std::vector<float> out = sample.data;
    const int channels = sample.channels == 2 ? 2 : 1;
    const std::vector<float> x = mono(sample);
    const long long length = static_cast<long long>(x.size());
    const double hop = sample.rate * PitchTrack::kHop;
    const long long edge = sample.rate / 100;  // つなぎ目を 10ms で混ぜる
    for (const Tune& tune : tunes) {
        if (tune.note < 0 || tune.note >= static_cast<int>(track.notes.size())) continue;
        const PitchNote& note = track.notes[tune.note];
        if (tune.shift == 0.0f && tune.correct == 0.0f && tune.flat == 0.0f && tune.smooth == 0.0f) continue;
        const long long from = static_cast<long long>(note.from * hop);
        const long long to = std::min(length, static_cast<long long>(note.to * hop));
        if (to - from < 4 * edge) continue;
        const auto pitchAt = [&](long long at) {
            const int frame = std::clamp(static_cast<int>(at / hop), note.from, note.to - 1);
            const float p = track.pitch[frame];
            return p > 0.0f && std::abs(p - note.center) < 3.0f ? p : note.center;
        };
        std::vector<double> periods(track.pitch.size(), sample.rate / 200.0);
        for (int f = note.from; f < note.to; ++f) {
            periods[f] = sample.rate / (440.0 * std::pow(2.0, (pitchAt(static_cast<long long>((f + 0.5) * hop)) - 69.0) / 12.0));
        }
        const std::vector<long long> marks = marksIn(x, from, to, periods, hop);
        const float center = tunedCenter(note, tune);
        const std::vector<float> shape = shapeOf(track, note, tune.smooth);
        std::vector<float> sum((to - from) * channels, 0.0f), weight(to - from, 0.0f);
        std::size_t nearest = 0;
        for (double ts = static_cast<double>(marks.front()); ts < to;) {
            while (nearest + 1 < marks.size() && std::abs(marks[nearest + 1] - ts) <= std::abs(marks[nearest] - ts)) ++nearest;
            const long long at = static_cast<long long>(ts);
            const double period = periods[std::min<std::size_t>(periods.size() - 1, static_cast<std::size_t>(at / hop))];
            const float now = pitchAt(at);
            const int frame = std::clamp(static_cast<int>(at / hop), note.from, note.to - 1);
            const float wanted = center + shape[frame - note.from] * (1.0f - tune.flat);
            const double ratio = std::clamp(std::pow(2.0, (wanted - now) / 12.0), 0.5, 2.0);
            const long long half = static_cast<long long>(period);
            for (long long k = -half; k <= half; ++k) {
                const long long into = at + k - from, source = marks[nearest] + k;
                if (into < 0 || into >= to - from || source < 0 || source >= length) continue;
                const float w = 0.5f + 0.5f * static_cast<float>(std::cos(3.14159265358979 * k / (half + 1.0)));
                for (int c = 0; c < channels; ++c) sum[into * channels + c] += w * sample.data[source * channels + c];
                weight[into] += w;
            }
            ts += period / ratio;
        }
        for (long long i = 0; i < to - from; ++i) {
            if (weight[i] <= 1e-4f) continue;
            const float mix = std::min(1.0f, static_cast<float>(std::min(i, to - from - 1 - i)) / edge);
            for (int c = 0; c < channels; ++c) {
                float& value = out[(from + i) * channels + c];
                value += (sum[i * channels + c] / std::max(weight[i], 0.5f) - value) * mix;
            }
        }
    }
    return out;
}

}  // namespace dropa
