#include "Project.h"

#include <algorithm>

namespace dropa {
namespace {

constexpr double kMaxBeats = 100000.0;

}  // namespace

Track* Project::findTrack(int id) {
    for (Track& track : tracks_) {
        if (track.id == id) return &track;
    }
    return nullptr;
}

bool Project::renameTrack(int id, std::string name) {
    Track* track = findTrack(id);
    if (!track || track->name == name) return false;
    track->name = std::move(name);
    return true;
}

bool Project::setNotes(int trackId, double from, double to, const std::vector<Note>& notes) {
    Track* track = findTrack(trackId);
    if (!track || !(from >= 0.0 && to > from && to <= kMaxBeats)) return false;
    const auto inRange = [&](double start) { return start >= from && start < to; };
    auto& all = track->notes;
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Note& n) { return inRange(n.start); }), all.end());
    for (const Note& n : notes) {
        if (n.pitch >= 0 && n.pitch <= 127 && inRange(n.start) && n.length > 0.0 && n.length <= kMaxBeats) {
            all.push_back(n);
            all.back().chord = std::clamp(n.chord, 0, 2);
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    return true;
}

bool Project::setChannel(int id, double volume, double pan, bool mute, bool solo) {
    Track* track = findTrack(id);
    if (!track) return false;
    ChannelStrip& strip = track->strip;
    strip.volume = std::clamp(volume, 0.0, kMaxGain);
    strip.pan = std::clamp(pan, -1.0, 1.0);
    strip.mute = mute;
    strip.solo = solo;
    return true;
}

bool Project::placeStrip(int id, int column, int row) {
    Track* track = findTrack(id);
    if (!track || column < 0 || column > 999 || row < 0 || row > 9) return false;
    track->strip.column = column;
    track->strip.row = row;
    return true;
}

void Project::setMaster(double volume) {
    master = std::clamp(volume, 0.0, kMaxGain);
}

void Project::setBpm(double value) {
    bpm = std::clamp(value, kMinBpm, kMaxBpm);
}

const Track& Project::addInstrumentTrack() {
    const int id = nextId_++;
    tracks_.push_back({id, ""});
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
