#include "Schedule.h"

#include <algorithm>
#include <cmath>

#include "Drums.h"
#include "PadShape.h"
#include "GuitarPlay.h"
#include "Strum.h"

namespace dropa {

// 曲の既定の強さと、音源側の「ふつう」は同じ大きさ
static_assert(kDefaultVelocity / 127.0f == kNormalVelocity);

namespace {

// SWING: 8 分の中の裏の 16 分を後ろへずらす(最大で 75% の跳ね方)。間の音は伸び縮みして順番は変わらない
double swung(double beat, double swing) {
    const double base = std::floor(beat * 2.0) / 2.0, at = beat - base, late = swing * 0.125;
    return base + (at < 0.25 ? at * (0.25 + late) / 0.25 : 0.25 + late + (at - 0.25) * (0.25 - late) / 0.25);
}

}  // namespace

std::vector<PlayNote> schedule(const Project& project) {
    std::vector<PlayNote> result;
    for (const Track& track : project.tracks()) {
        if (track.automation) continue;  // 残っているノートは鳴らさない
        if (track.audio) for (const Clip& clip : track.clips) {
            PlayNote play{clip.start, clip.start + clipBeats(clip, project.bpm), 0, track.id};
            play.sample = clip.sample;
            play.clip = true;
            result.push_back(std::move(play));
        }
        if (track.guitar) {  // ギターの MIDI は、役目ごとに読み替える
            std::vector<PlayNote> strings = guitarPlay(project, track);
            strum(strings, track.knobsGuitar, project.bpm);
            for (PlayNote& play : strings) {  // 拍で持っていた時刻を、弾いてからの秒に直す
                const auto since = [&](float beat) { return static_cast<float>((std::max)(0.0, (beat - play.start) * 60.0 / project.bpm)); };
                GuitarTiming& t = play.timing;
                t.bendAt = since(t.bendAt);
                if (t.releaseAt >= 0) t.releaseAt = since(t.releaseAt);
                t.vibratoFrom = since(t.vibratoFrom);
                if (t.vibratoTo < 1e8f) t.vibratoTo = since(t.vibratoTo);
            }
            result.insert(result.end(), strings.begin(), strings.end());
        }
        if (!track.audio && !track.guitar) for (const Note& note : track.notes) {
            PlayNote play{note.start, note.start + note.length, note.pitch, track.id};
            play.velocity = note.velocity / 127.0f;  // 曲は 1〜127、音源は 0〜1
            if (track.drum) {
                if (!drums::isPad(note.pitch)) continue;  // 段の無い高さは鳴らさない
                play.start = swung(play.start, track.swing);
                play.end = swung(play.end, track.swing);
                play.sample = drums::padSound(track, note.pitch);
                if (!play.sample) continue;  // 音を外した楽器は鳴らさない
                play.stop = note.chord == 1 && drums::isCymbal(note.pitch);
            }
            else play.pitch = std::clamp(note.pitch + project.transposeAt(note.start), 0, 127);  // ドラムは移調しない
            play.bass808 = !track.drum && track.bass808;
            play.knobs808 = track.knobs808;
            result.push_back(std::move(play));
        }
    }
    std::sort(result.begin(), result.end(), [](const PlayNote& a, const PlayNote& b) { return a.start < b.start; });
    return result;
}

std::array<float, kMaxSends> sendAmounts(const Project& project, const Track& track) {
    std::array<float, kMaxSends> amounts{};
    for (std::size_t i = 0; i < project.sends.size() && i < kMaxSends; ++i) {
        const auto found = track.sends.find(project.sends[i].id);
        if (found != track.sends.end()) amounts[i] = static_cast<float>(found->second);
    }
    return amounts;
}

Mix mixdown(const Project& project) {
    const auto& tracks = project.tracks();
    const bool solo = std::any_of(tracks.begin(), tracks.end(), [](const Track& t) { return t.strip.solo; });
    Mix mix;
    mix.master = static_cast<float>(project.master);
    mix.inserts = project.inserts;
    mix.sends = project.sends;
    for (const Track& track : tracks) {
        const ChannelStrip& s = track.strip;
        const double gain = s.mute || (solo && !s.solo) ? 0.0 : s.volume;
        // 中央はそのまま、寄せた側の反対だけを下げる
        mix.channels.push_back({track.id, static_cast<float>(gain * std::min(1.0, 1.0 - s.pan)),
                                static_cast<float>(gain * std::min(1.0, 1.0 + s.pan)), track.inserts, sendAmounts(project, track)});
        if (const auto* points = project.pointsFor(track)) mix.channels.back().points = *points;
    }
    return mix;
}

}  // namespace dropa
