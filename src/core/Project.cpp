#include "Project.h"

#include <algorithm>

namespace dropa {

void Project::setBpm(double value) {
    bpm = std::clamp(value, kMinBpm, kMaxBpm);
}

const Track& Project::addInstrumentTrack() {
    const int id = nextId_++;
    tracks_.push_back({id, "仮音源 " + std::to_string(id)});
    return tracks_.back();
}

void Project::restoreTrack(Track track) {
    nextId_ = std::max(nextId_, track.id + 1);
    tracks_.push_back(std::move(track));
}

bool Project::removeTrack(int id) {
    const auto it = std::find_if(tracks_.begin(), tracks_.end(),
                                 [id](const Track& t) { return t.id == id; });
    if (it == tracks_.end()) return false;
    tracks_.erase(it);
    return true;
}

}  // namespace dropa
