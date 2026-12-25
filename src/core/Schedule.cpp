#include "Schedule.h"

#include <algorithm>

namespace dropa {

std::vector<PlayNote> schedule(const Project& project) {
    std::vector<PlayNote> result;
    for (const Track& track : project.tracks()) {
        for (const Clip& clip : track.clips) {
            for (const Note& note : clip.notes) {
                if (note.start >= clip.length) continue;
                result.push_back({clip.start + note.start,
                                  clip.start + std::min(clip.length, note.start + note.length), note.pitch});
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const PlayNote& a, const PlayNote& b) { return a.start < b.start; });
    return result;
}

}  // namespace dropa
