#include "Strum.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dropa {
namespace {
constexpr double kDrift = 0.010, kJitter = 0.014;  // 秒。GuitarSet で測った人の揺れ(Guitar検証.md)
constexpr double kJoin = 0.1;  // 拍。次の指示との隙間がこれ以下なら、つなげて打ったとみなす

// 種から決まる、平均 0・標準偏差 1 くらいの乱数
double noise(std::uint64_t seed) {
    double sum = 0.0;
    for (int i = 0; i < 4; ++i) {
        seed += 0x9e3779b97f4a7c15ull;
        std::uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        sum += static_cast<double>((z ^ (z >> 31)) >> 11) / 9007199254740992.0 - 0.5;
    }
    return sum * 1.7320508;
}

// 隣の弦とのずれ(秒)。0 で 40ms、真ん中で 7.4ms、1 で 1.5ms
double gapSeconds(double speed) {
    const double slow = 0.040, middle = 0.0074, fast = 0.0015;
    return speed < 0.5 ? slow * std::pow(middle / slow, speed * 2) : middle * std::pow(fast / middle, speed * 2 - 1);
}

}  // namespace

void strum(std::vector<PlayNote>& notes, const GuitarKnobs& knobs, double bpm) {
    std::sort(notes.begin(), notes.end(), [](const PlayNote& a, const PlayNote& b) {
        return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
    });
    const double perSecond = bpm / 60.0, loose = knobs[0] * 2.0, gap = gapSeconds(knobs[1]);
    std::vector<double> written, until;  // ずらす前の、打ち込んだ位置と終わり
    for (const PlayNote& n : notes) {
        written.push_back(n.start);
        until.push_back(n.end);
    }
    for (std::size_t i = 0, next = 0; i < notes.size(); i = next) {
        const double beat = notes[i].start;
        for (next = i + 1; next < notes.size() && notes[next].start - beat < 1e-6;) ++next;
        // 8分の裏はアップ(高い音から)、ほかはダウン
        const bool up = static_cast<long long>(std::floor(beat * 2.0 + 0.5)) % 2 != 0;
        const std::uint64_t seed = static_cast<std::uint64_t>(std::llround(beat * 960.0)) * 1000003ull + notes[i].track;
        // ゆっくりした走り・もたり: 1.7 拍ごとの点をなめらかにつなぐ
        const double at = beat / 1.7, base = std::floor(at), t = at - base, ease = t * t * (3 - 2 * t);
        const auto point = [&](double p) { return noise(static_cast<std::uint64_t>(p) * 31ull + notes[i].track * 7919ull); };
        const double drift = point(base) * (1 - ease) + point(base + 1) * ease;
        const double offset = loose * (kDrift * drift + kJitter * noise(seed));
        const double spread = gap * std::exp(0.46 * noise(seed + 17));
        for (std::size_t k = i; k < next; ++k) {
            const std::size_t order = up ? next - 1 - k : k - i;
            PlayNote& note = notes[k];
            const double start = (std::max)(0.0, beat + (offset + spread * order) * perSecond);
            note.end = (std::max)(note.end, start + 0.05 * perSecond);
            note.start = start;
            if (up && next - i > 1) note.velocity *= 0.75f;
        }
    }
    // つなげて打った弦は、次にその弦を弾くまで鳴らしておく(手は、指示の切れ目で弦を止めない)
    for (std::size_t i = 0; i < notes.size(); ++i) {
        for (std::size_t k = i + 1; k < notes.size(); ++k) {
            if (notes[k].string != notes[i].string || written[k] <= written[i] + 1e-6) continue;
            if (written[k] <= until[i] + kJoin) notes[i].end = (std::max)(notes[i].end, notes[k].start);
            break;
        }
    }
}

}  // namespace dropa
