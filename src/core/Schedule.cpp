#include "Schedule.h"

#include <algorithm>

namespace dropa {

std::vector<PlayNote> schedule(const Project& project) {
    std::vector<PlayNote> result;
    for (const Track& track : project.tracks()) {
        for (const Note& note : track.notes) result.push_back({note.start, note.start + note.length, note.pitch, track.id});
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
