#include "Schedule.h"

#include <algorithm>

#include "Drums.h"

namespace dropa {

// 曲の既定の強さと、音源側の「ふつう」は同じ大きさ
static_assert(kDefaultVelocity / 127.0f == kNormalVelocity);

std::vector<PlayNote> schedule(const Project& project) {
    std::vector<PlayNote> result;
    for (const Track& track : project.tracks()) {
        for (const Note& note : track.notes) {
            PlayNote play{note.start, note.start + note.length, note.pitch, track.id};
            play.velocity = note.velocity / 127.0f;  // 曲は 1〜127、音源は 0〜1
            if (track.drum) {
                if (!drums::isPad(note.pitch)) continue;  // 段の無い高さは鳴らさない
                const auto loaded = track.pads.find(note.pitch);
                play.sample = loaded != track.pads.end() ? loaded->second : drums::builtin(note.pitch);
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

Mix mixdown(const Project& project) {
    const auto& tracks = project.tracks();
    const bool solo = std::any_of(tracks.begin(), tracks.end(), [](const Track& t) { return t.strip.solo; });
    Mix mix;
    mix.master = static_cast<float>(project.master);
    for (const Track& track : tracks) {
        const ChannelStrip& s = track.strip;
        const double gain = s.mute || (solo && !s.solo) ? 0.0 : s.volume;
        // 中央はそのまま、寄せた側の反対だけを下げる
        mix.channels.push_back({track.id, static_cast<float>(gain * std::min(1.0, 1.0 - s.pan)),
                                static_cast<float>(gain * std::min(1.0, 1.0 + s.pan))});
    }
    return mix;
}

}  // namespace dropa
