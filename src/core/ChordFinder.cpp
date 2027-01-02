#include "ChordFinder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

#include "Alive.h"

namespace dropa {

namespace {

constexpr int kFft = 8192;
constexpr double kRate = 12000.0;  // これより上の倍音は見ない
constexpr int kHarmonics = 6;
constexpr int kOffsets[kHarmonics] = {0, 12, 19, 24, 28, 31};  // 倍音が何半音上に出るか
constexpr int kBins = kNotes + 31;
const double kPi = std::acos(-1.0);

void fft(std::vector<std::complex<float>>& x, const std::vector<std::complex<float>>& turn) {
    for (std::size_t i = 1, j = 0; i < x.size(); ++i) {
        std::size_t bit = x.size() >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (std::size_t half = 1; half < x.size(); half <<= 1)
        for (std::size_t i = 0; i < x.size(); i += half * 2)
            for (std::size_t k = 0; k < half; ++k) {
                const auto v = x[i + half + k] * turn[k * (x.size() / 2 / half)];
                x[i + half + k] = x[i + k] - v;
                x[i + k] += v;
            }
}

struct Peak {
    int frame;
    float note, power;  // note は半音単位の高さ(端数つき)
};

// 半音ごとの強さから、元になっている高さを求める(足し引きなしで、重ねて一番近い組み合わせ)
void separate(const std::array<float, kBins>& heard, float* out) {
    float weight[kHarmonics];
    for (int h = 0; h < kHarmonics; ++h) weight[h] = std::pow(0.6f, static_cast<float>(h));
    for (int n = 0; n < kNotes; ++n) out[n] = heard[n];
    for (int step = 0; step < 30; ++step) {
        std::array<float, kBins> made{};
        for (int n = 0; n < kNotes; ++n)
            for (int h = 0; h < kHarmonics; ++h) made[n + kOffsets[h]] += out[n] * weight[h];
        for (int n = 0; n < kNotes; ++n) {
            float up = 0.0f, down = 1e-9f;
            for (int h = 0; h < kHarmonics; ++h) {
                up += weight[h] * heard[n + kOffsets[h]];
                down += weight[h] * made[n + kOffsets[h]];
            }
            out[n] *= up / down;
        }
    }
}

}  // namespace

NoteFrames analyzeNotes(const Sample& sample) {
    NoteFrames result;
    if (sample.rate <= 0) return result;
    const std::size_t channels = sample.channels == 2 ? 2 : 1;
    const int step = std::max(1, static_cast<int>(std::lround(sample.rate / kRate)));
    const double rate = static_cast<double>(sample.rate) / step;
    const std::size_t length = sample.data.size() / channels / step, hop = kFft / 4;
    if (length < kFft) return result;
    result.hop = hop / rate;

    std::vector<std::complex<float>> turn(kFft / 2), x(kFft);
    for (int k = 0; k < kFft / 2; ++k) turn[k] = std::polar(1.0f, static_cast<float>(-2.0 * kPi * k / kFft));
    std::vector<float> window(kFft), level(kFft / 2);
    for (int i = 0; i < kFft; ++i) window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / kFft));

    // 1) 区切りごとに、周りより飛び出た周波数だけを拾う(太鼓のような広い雑音は残らない)
    std::vector<Peak> peaks;
    double sine = 0.0, cosine = 0.0;  // 曲全体の調律のずれ
    const std::size_t count = (length - kFft) / hop + 1;
    for (std::size_t f = 0; f < count; ++f) {
        if (f % 256 == 0) alive();
        for (int i = 0; i < kFft; ++i) {
            const std::size_t at = (f * hop + i) * step;
            float v = 0.0f;
            for (int s = 0; s < step; ++s) v += sample.data[(at + s) * channels] + sample.data[(at + s) * channels + channels - 1];
            x[i] = v * window[i] / (2.0f * step);
        }
        fft(x, turn);
        for (int k = 0; k < kFft / 2; ++k) level[k] = std::abs(x[k]) * 4.0f / kFft;
        for (int k = 20; k < kFft / 2 - 40; ++k) {
            const float v = level[k];
            if (v < 0.002f || v <= level[k - 1] || v < level[k + 1]) continue;
            float around = 0.0f;
            for (int i = -16; i <= 16; ++i) around += level[k + i];
            if (v < around / 33 * 3.0f) continue;
            const double a = std::log(level[k - 1] + 1e-9), b = std::log(v), c = std::log(level[k + 1] + 1e-9);
            const double shift = std::abs(a - 2 * b + c) > 1e-9 ? 0.5 * (a - c) / (a - 2 * b + c) : 0.0;
            const double note = 69.0 + 12.0 * std::log2((k + shift) * rate / kFft / 440.0);
            if (note < kLowNote - 0.5 || note >= kLowNote + kBins - 0.5) continue;
            const float power = std::sqrt(v);
            peaks.push_back({static_cast<int>(f), static_cast<float>(note), power});
            sine += power * std::sin(2.0 * kPi * note), cosine += power * std::cos(2.0 * kPi * note);
        }
    }

    // 2) 調律のずれを直して半音に寄せ、倍音を元の音にまとめる
    const double off = std::atan2(sine, cosine) / (2.0 * kPi);
    result.values.assign(count * kNotes, 0.0f);
    std::size_t next = 0;
    for (std::size_t f = 0; f < count; ++f) {
        if (f % 256 == 0) alive();
        std::array<float, kBins> heard{};
        bool any = false;
        for (; next < peaks.size() && peaks[next].frame == static_cast<int>(f); ++next) {
            const int bin = static_cast<int>(std::lround(peaks[next].note - off)) - kLowNote;
            if (bin >= 0 && bin < kBins) heard[bin] += peaks[next].power, any = true;
        }
        if (any) separate(heard, &result.values[f * kNotes]);
    }
    return result;
}

std::vector<BeatChord> chordsPerBeat(const NoteFrames& notes, double start, double bpm) {
    static constexpr int kShapes[][4] = {{0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}, {0, 4, 7, 11},
                                         {0, 3, 7, 10}, {0, 5, 7, -1}, {0, 3, 6, -1}};
    static constexpr float kCosts[] = {0.0f, 0.0f, 0.04f, 0.04f, 0.04f, 0.08f, 0.07f};
    constexpr int kChords = 7 * 12;
    std::vector<BeatChord> out;
    const std::size_t frames = notes.values.size() / kNotes;
    if (!frames || !(bpm > 0.0)) return out;
    const double beat = 60.0 / bpm, middle = notes.hop * 2;  // 区切りの真ん中は、頭から半分の長さの所
    const int first = static_cast<int>(std::ceil(start - 0.5)), last = static_cast<int>(start + (frames * notes.hop + middle) / beat);

    std::vector<int> beats;
    std::vector<std::array<float, kChords>> scores;
    std::vector<int> basses;
    for (int b = std::max(0, first); b <= last; ++b) {
        const double from = (b - start) * beat, to = from + beat;
        std::array<float, 12> chroma{}, low{};
        for (double f = std::max(0.0, std::ceil((from - middle) / notes.hop)); f < frames && f * notes.hop + middle < to; ++f) {
            const float* v = &notes.values[static_cast<std::size_t>(f) * kNotes];
            for (int n = 0; n < kNotes; ++n) {
                const int pitch = kLowNote + n;
                if (pitch < 52) low[pitch % 12] += v[n];
                if (pitch >= 48 && pitch < 84) chroma[pitch % 12] += v[n];
            }
        }
        float norm = 0.0f;
        for (float c : chroma) norm += c * c;
        if (norm < 0.01f) continue;
        norm = std::sqrt(norm);
        const auto top = std::max_element(low.begin(), low.end());
        const int bass = *top > norm * 0.2f ? static_cast<int>(top - low.begin()) : -1;
        std::array<float, kChords> score{};
        for (int c = 0; c < kChords; ++c) {
            const int root = c % 12, shape = c / 12;
            float sum = 0.0f;
            int size = 0;
            for (int t : kShapes[shape])
                if (t >= 0) sum += chroma[(root + t) % 12], ++size;
            score[c] = sum / norm / std::sqrt(static_cast<float>(size)) - kCosts[shape] + (root == bass ? 0.08f : 0.0f);
        }
        beats.push_back(b), scores.push_back(score), basses.push_back(bass);
    }
    if (beats.empty()) return out;

    // 1拍だけのぶれで和音が変わらないよう、全体で一番自然な並びを選ぶ(小節の頭は変わりやすい)
    std::vector<std::array<int, kChords>> came(beats.size());
    std::array<float, kChords> total = scores[0];
    for (std::size_t i = 1; i < beats.size(); ++i) {
        const float change = beats[i] % 4 == 0 ? 0.05f : beats[i] % 2 == 0 ? 0.1f : 0.16f;
        const int best = static_cast<int>(std::max_element(total.begin(), total.end()) - total.begin());
        const float from = total[best] - change;
        for (int c = 0; c < kChords; ++c) {
            came[i][c] = total[c] >= from ? c : best;
            total[c] = std::max(total[c], from) + scores[i][c];
        }
    }
    std::vector<int> picked(beats.size());
    picked.back() = static_cast<int>(std::max_element(total.begin(), total.end()) - total.begin());
    for (std::size_t i = beats.size() - 1; i > 0; --i) picked[i - 1] = came[i][picked[i]];
    for (std::size_t i = 0; i < beats.size(); ++i) {
        const int root = picked[i] % 12, shape = picked[i] / 12;
        if (scores[i][picked[i]] < 0.6f) continue;  // どの和音にも似ていない
        int mask = 0;
        for (int t : kShapes[shape])
            if (t >= 0) mask |= 1 << (root + t) % 12;
        const int bass = basses[i] >= 0 && (mask >> basses[i] & 1) ? basses[i] : root;
        out.push_back({beats[i], bass, mask});
    }
    return out;
}

std::vector<KeyGuess> findKey(const NoteFrames& notes) {
    // 調ごとの、12の音の現れやすさ(Krumhansl と Kessler の聴取実験の値)
    static constexpr double kMajor[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static constexpr double kMinor[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    std::array<double, 12> heard{};
    for (std::size_t i = 0; i < notes.values.size(); ++i) heard[(kLowNote + i % kNotes) % 12] += notes.values[i];
    double mean = 0.0, spread = 0.0;
    for (double v : heard) mean += v / 12;
    for (double v : heard) spread += (v - mean) * (v - mean);
    if (spread <= 1e-9) return {};

    std::vector<std::pair<double, KeyGuess>> scores;
    for (const bool minor : {false, true}) {
        const double* shape = minor ? kMinor : kMajor;
        double middle = 0.0, size = 0.0;
        for (int i = 0; i < 12; ++i) middle += shape[i] / 12;
        for (int i = 0; i < 12; ++i) size += (shape[i] - middle) * (shape[i] - middle);
        for (int tonic = 0; tonic < 12; ++tonic) {
            double sum = 0.0;
            for (int i = 0; i < 12; ++i) sum += (heard[(tonic + i) % 12] - mean) * (shape[i] - middle);
            scores.push_back({sum / std::sqrt(spread * size), {minor ? (tonic + 3) % 12 : tonic, minor}});
        }
    }
    std::sort(scores.begin(), scores.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    return {scores[0].second, scores[1].second};
}

}  // namespace dropa
