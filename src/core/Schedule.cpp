#include "Schedule.h"

#include <algorithm>

namespace dropa {

std::vector<PlayNote> schedule(const Project& project) {
    std::vector<PlayNote> result;
    for (const Track& track : project.tracks()) {
        for (const Note& note : track.notes) result.push_back({note.start, note.start + note.length, note.pitch});
    }
    std::sort(result.begin(), result.end(), [](const PlayNote& a, const PlayNote& b) { return a.start < b.start; });
    return result;
}

}  // namespace dropa
