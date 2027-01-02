#include "GuitarPlay.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace dropa {
namespace {
using namespace guitar;
constexpr double kSame = 1e-6;

struct Found { Shape shape{}; double score = -1e9; };

int fretted(const Shape& s) {  // 押さえている所でいちばん低いフレット。開放だけなら 0
    int low = 0;
    for (int f : s) if (f > 0 && (!low || f < low)) low = f;
    return low;
}

double middle(const Shape& s) {
    int sum = 0, n = 0;
    for (int f : s) if (f > 0) { sum += f; ++n; }
    return n ? static_cast<double>(sum) / n : 0.0;
}

// 指4本で押さえられるか。一番低いフレットは、人差し指でまとめて押さえられる
int fingers(const Shape& s) {
    const int low = fretted(s);
    int all = 0, above = 0, first = -1;
    for (int i = 0; i < 6; ++i) {
        if (s[i] > 0) ++all;
        if (s[i] > low) ++above;
        if (s[i] == low && first < 0) first = i;
    }
    for (int i = first; first >= 0 && i < 6; ++i) if (s[i] == 0) return all;  // 開放弦をまたいでは押さえられない
    return all ? (std::min)(all, above + 1) : 0;
}

void search(int position, int string, Shape& shape, int bass, unsigned mask, unsigned needed, Found& best) {
    if (string == 6) {
        unsigned covered = 0;
        int sounding = 0, open = 0, high = 0;
        for (int i = 0; i < 6; ++i) {
            if (shape[i] < 0) continue;
            covered |= 1u << ((kOpen[i] + shape[i]) % 12);
            ++sounding;
            open += shape[i] == 0;
            high = (std::max)(high, shape[i]);
        }
        const int used = fingers(shape);
        // コードの音がそろわない形と、開放弦を高い押さえ方に混ぜる形は使わない
        if (used > 4 || (covered & needed) != needed || sounding < 3 || (open && high > 3)) return;
        const double score = 3.0 * sounding + open - 2.0 * used - (high ? high - fretted(shape) : 0);
        if (score > best.score) best = {shape, score};
        return;
    }
    bool started = false;
    for (int i = 0; i < string; ++i) started = started || shape[i] >= 0;
    const auto fits = [&](int fret) {
        const int pc = (kOpen[string] + fret) % 12;
        if (!(mask >> pc & 1) || (!started && pc != bass)) return;
        shape[string] = fret;
        search(position, string + 1, shape, bass, mask, needed, best);
    };
    if (position <= 3) fits(0);
    for (int fret = position; fret < position + 4; ++fret) fits(fret);
    shape[string] = -1;
    if (!started) search(position, string + 1, shape, bass, mask, needed, best);  // 鳴らさないのは低い弦だけ
}

// パワーコード(根音と5度だけ)は、6弦か5弦をベースにした低い3本で押さえる
std::vector<Shape> powerShapes(int bass, int above) {  // above はベースから、もう一方の音までの半音(7 か、裏返しの 5)
    std::vector<Shape> result;
    for (int string = 0; string < 2; ++string) {
        const int fret = (bass - kOpen[string] % 12 + 12) % 12;
        Shape shape{-1, -1, -1, -1, -1, -1};
        const int rise[3] = {0, above, 12};
        for (int i = 0; i < 3; ++i) shape[string + i] = fret + rise[i] - (kOpen[string + i] - kOpen[string]);
        result.push_back(shape);
    }
    // 低いフレットの形を先に
    const auto root = [](const Shape& s) { return s[0] >= 0 ? s[0] : s[1]; };
    if (root(result[1]) < root(result[0])) std::swap(result[0], result[1]);
    return result;
}

// その時刻の押さえ方。まだコードが無ければ、次のコードの形(それも無ければ開放弦)
const GuitarChord* at(const std::vector<GuitarChord>& chords, double beat) {
    const GuitarChord* found = chords.empty() ? nullptr : &chords.front();
    for (const GuitarChord& c : chords) {
        if (c.start <= beat + kSame) found = &c;
    }
    return found;
}

// メロディを弾く弦。押さえたまま指が届く所(と開放弦)を先に選ぶ
int stringFor(int pitch, const Shape* shape) {
    const int low = shape ? (std::max)(1, fretted(*shape)) : 1;
    int best = 0;
    double cost = 1e9;
    for (int s = 0; s < 6; ++s) {
        const int fret = pitch - kOpen[s];
        if (fret < 0 || fret > kFrets) continue;
        const bool reach = !shape || fret == 0 || (fret >= low - 1 && fret <= low + 4);
        const double value = (reach ? 0.0 : 100.0) + (shape ? std::abs(fret - middle(*shape)) : fret);
        if (value < cost) { cost = value; best = s; }
    }
    return best;
}

// 鳴らさない弦を弾く指示が来た時は、届く範囲のコードの音を足す
int chordFret(const Shape& shape, int string) {
    unsigned mask = 0;
    for (int i = 0; i < 6; ++i) if (shape[i] >= 0) mask |= 1u << ((kOpen[i] + shape[i]) % 12);
    const int low = (std::max)(1, fretted(shape));
    if (mask >> (kOpen[string] % 12) & 1 && low <= 3) return 0;
    for (int fret = low; fret < low + 4; ++fret) if (mask >> ((kOpen[string] + fret) % 12) & 1) return fret;
    return -1;
}

// 曲げと揺れの段は、鳴っている音の途中からでもかかる(置いた所から上がり、引いた長さだけ揺れる)
void bendNote(const Track& track, PlayNote& play) {
    const bool own = play.technique & 4;  // 音そのものに付けた揺れは、全体にかける
    double from = 1e18, to = -1e18;
    for (const int key : {kHalf, kWhole, kRelease, kVibrato}) {  // 戻しは、上げた指定の後で見る
        for (const Note& n : track.notes) {
            if (n.pitch != key || n.start >= play.end - kSame || n.start + n.length <= play.start + kSame) continue;
            const double at = (std::max)(n.start, play.start);
            if (key == kVibrato) {
                from = (std::min)(from, at);
                to = (std::max)(to, n.start + n.length);
            } else if (key != kRelease) {
                play.technique = (play.technique & 4) | (key == kHalf ? 1 : 2);
                play.timing.bendAt = static_cast<float>(at);
            } else if (n.start <= play.start + kSame && !(play.technique & 3)) {
                play.technique = (play.technique & 4) | 3;  // 頭からの戻しは、上げた所から始める
                play.timing.releaseAt = static_cast<float>(at);
            } else if (play.technique & 3) {
                play.timing.releaseAt = static_cast<float>(at);
            }
        }
    }
    if (to < from) return;
    play.technique |= 4;
    if (own) return;
    play.timing.vibratoFrom = static_cast<float>(from);
    play.timing.vibratoTo = static_cast<float>(to);
}

int stringKey(int pitch) {
    for (int s = 0; s < 6; ++s) if (kStringKeys[s] == pitch) return s;
    return -1;
}
}  // namespace

std::vector<Shape> guitarShapes(const std::vector<int>& pitches) {
    if (pitches.empty()) return {};
    const int bass = *std::min_element(pitches.begin(), pitches.end()) % 12;
    unsigned mask = 0;
    for (int p : pitches) mask |= 1u << (p % 12);
    static thread_local std::map<unsigned, std::vector<Shape>> known;
    const unsigned key = mask | static_cast<unsigned>(bass) << 12;
    if (const auto it = known.find(key); it != known.end()) return it->second;

    int tones = 0;
    for (int pc = 0; pc < 12; ++pc) tones += mask >> pc & 1;
    for (const int above : {7, 5}) {
        if (tones == 2 && (mask >> ((bass + above) % 12) & 1)) return known[key] = powerShapes(bass, above);
    }
    unsigned needed = mask;
    if (tones >= 4) needed &= ~(1u << ((bass + 7) % 12));  // 4和音からは、5度は省ける

    // 低いフレットから5つの区画に分け、区画ごとに一番弾きやすい形を残す
    std::array<Found, 5> zones{};
    for (int position = 1; position <= 12; ++position) {
        Found best;
        Shape shape{-1, -1, -1, -1, -1, -1};
        search(position, 0, shape, bass, mask, needed, best);
        if (best.score < -1e8) continue;
        const int low = fretted(best.shape);
        const bool open = std::find(best.shape.begin(), best.shape.end(), 0) != best.shape.end();
        const int zone = open || low <= 2 ? 0 : low <= 4 ? 1 : low <= 6 ? 2 : low <= 9 ? 3 : 4;
        if (best.score > zones[static_cast<std::size_t>(zone)].score) zones[static_cast<std::size_t>(zone)] = best;
    }
    std::vector<Shape> result;
    for (const Found& f : zones) if (f.score > -1e8) result.push_back(f.shape);
    known[key] = result;
    return result;
}

std::vector<GuitarChord> guitarChords(const Project& project, const Track& track) {
    struct Tone { double start, end; int pitch, position; };
    std::vector<Tone> tones;
    std::vector<double> edges;
    for (const Note& n : track.notes) {
        if (n.pitch < kChordLow || n.pitch >= kMelodyLow) continue;
        tones.push_back({n.start, n.start + n.length, std::clamp(n.pitch + project.transposeAt(n.start), 0, 127), n.technique});
        edges.push_back(n.start);
        edges.push_back(n.start + n.length);
    }
    std::sort(edges.begin(), edges.end());
    std::vector<GuitarChord> result;
    double previous = -1.0;  // 直前の形の真ん中のフレット
    for (std::size_t i = 0; i + 1 < edges.size(); ++i) {
        if (edges[i + 1] - edges[i] < kSame) continue;
        std::vector<int> pitches;
        unsigned mask = 0;
        int lowest = 128, position = 0;
        for (const Tone& t : tones) {
            if (t.start > edges[i] + kSame || t.end < edges[i + 1] - kSame) continue;
            pitches.push_back(t.pitch);
            mask |= 1u << (t.pitch % 12);
            if (t.pitch < lowest) { lowest = t.pitch; position = t.position; }
        }
        if ((mask & (mask - 1)) == 0) continue;  // 1つの音だけは、コードにしない
        GuitarChord chord{edges[i], edges[i + 1], guitarShapes(pitches), 0};
        if (chord.shapes.empty()) continue;
        if (position >= 1) chord.pick = (std::min)(position, static_cast<int>(chord.shapes.size())) - 1;
        else {
            double cost = 1e9;
            for (std::size_t k = 0; k < chord.shapes.size(); ++k) {
                const double m = middle(chord.shapes[k]);
                const double value = (previous < 0 ? 0.0 : std::abs(m - previous)) + 0.6 * m;
                if (value < cost) { cost = value; chord.pick = static_cast<int>(k); }
            }
        }
        previous = middle(chord.shapes[static_cast<std::size_t>(chord.pick)]);
        result.push_back(std::move(chord));
    }
    return result;
}

std::vector<PlayNote> guitarPlay(const Project& project, const Track& track) {
    const std::vector<GuitarChord> chords = guitarChords(project, track);
    const auto shapeAt = [&](double beat) -> const Shape* {
        const GuitarChord* c = at(chords, beat);
        return c ? &c->shapes[static_cast<std::size_t>(c->pick)] : nullptr;
    };
    std::vector<PlayNote> result;
    const auto pluck = [&](const Note& from, double start, double end, int string, int fret) {
        PlayNote play{start, end, kOpen[string] + fret, track.id};
        play.velocity = from.velocity / 127.0f;
        play.guitar = true;
        play.string = string;
        play.technique = from.technique;
        play.timing.bendAt = play.timing.vibratoFrom = static_cast<float>(start);
        result.push_back(std::move(play));
    };
    // コードの帯は押さえ方を決めるだけで、鳴らすのは弦とストラムの指示。C4 から上はメロディ
    for (const Note& n : track.notes) {
        const int string = stringKey(n.pitch);
        if (string >= 0 || n.pitch == kStrumKey) {
            const Shape* shape = shapeAt(n.start);
            for (int s = 0; s < 6; ++s) {
                if (string >= 0 && s != string) continue;
                int fret = shape ? (*shape)[static_cast<std::size_t>(s)] : 0;
                if (fret < 0 && string >= 0) fret = chordFret(*shape, s);
                if (fret >= 0) pluck(n, n.start, n.start + n.length, s, fret);
            }
        }
        if (n.pitch < kMelodyLow) continue;
        int pitch = std::clamp(n.pitch + project.transposeAt(n.start), 0, 127);
        while (pitch < kOpen[0]) pitch += 12;
        while (pitch > kOpen[5] + kFrets) pitch -= 12;
        const int s = stringFor(pitch, shapeAt(n.start));
        pluck(n, n.start, n.start + n.length, s, pitch - kOpen[s]);
    }

    std::stable_sort(result.begin(), result.end(), [](const PlayNote& a, const PlayNote& b) { return a.start < b.start; });
    // 切り替え(置いた所から)と、重なる音だけの奏法
    int last[6] = {-1, -1, -1, -1, -1, -1};
    for (PlayNote& play : result) {
        double hand = -1.0, mute = -1.0;
        bendNote(track, play);
        for (const Note& n : track.notes) {
            if (n.start > play.start + kSame) continue;
            if ((n.pitch == kFinger || n.pitch == kPick) && n.start >= hand) {
                hand = n.start;
                play.style = (play.style & ~Finger) | (n.pitch == kFinger ? Finger : 0);
            }
            if ((n.pitch == kMute || n.pitch == kBridge || n.pitch == kRing) && n.start >= mute) {
                mute = n.start;
                play.style = (play.style & ~(Muted | Bridged)) | (n.pitch == kMute ? Muted : n.pitch == kBridge ? Bridged : 0);
            }
            if (play.start < n.start + n.length - kSame) {
                if (n.pitch == kSlide) play.style |= Slid;
                if (n.pitch == kHammer) play.style |= Hammered;
                if (n.pitch == kHarmonics) play.style |= Harmonic;
            }
        }
        const int fret = play.pitch - kOpen[play.string];
        if (play.style & Slid) {  // 同じ弦の前の場所から滑る。無ければ2フレット下から
            const int from = last[play.string] < 0 || last[play.string] == fret ? -2 : last[play.string] - fret;
            play.slide = std::clamp(from, -5, 5);
        }
        last[play.string] = fret;
    }
    return result;
}

}  // namespace dropa
