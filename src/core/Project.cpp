#include "Project.h"

#include <algorithm>

namespace dropa {
namespace {

constexpr double kMaxBeats = 100000.0;
constexpr double kMinLength = 0.25;  // 16分音符

bool fits(const Track& track, int ignoreId, double start, double length) {
    if (!(start >= 0.0 && start <= kMaxBeats && length >= kMinLength && length <= kMaxBeats)) return false;
    return std::none_of(track.clips.begin(), track.clips.end(), [&](const Clip& c) {
        return c.id != ignoreId && start < c.start + c.length && c.start < start + length;
    });
}

}  // namespace

Track* Project::findTrack(int id) {
    for (Track& track : tracks_) {
        if (track.id == id) return &track;
    }
    return nullptr;
}

Clip* Project::findClip(int trackId, int clipId) {
    if (Track* track = findTrack(trackId)) {
        for (Clip& clip : track->clips) {
            if (clip.id == clipId) return &clip;
        }
    }
    return nullptr;
}

bool Project::renameTrack(int id, std::string name) {
    Track* track = findTrack(id);
    if (!track || track->name == name) return false;
    track->name = std::move(name);
    return true;
}

bool Project::addClip(int trackId, double start, double length) {
    Track* track = findTrack(trackId);
    if (!track || !fits(*track, 0, start, length)) return false;
    track->clips.push_back({nextClipId_++, start, length, {}});
    return true;
}

bool Project::moveClip(int trackId, int clipId, double start, double length) {
    Clip* clip = findClip(trackId, clipId);
    if (!clip || !fits(*findTrack(trackId), clipId, start, length)) return false;
    clip->start = start;
    clip->length = length;
    return true;
}

bool Project::removeClip(int trackId, int clipId) {
    Track* track = findTrack(trackId);
    if (!track || !findClip(trackId, clipId)) return false;
    auto& clips = track->clips;
    clips.erase(std::remove_if(clips.begin(), clips.end(), [clipId](const Clip& c) { return c.id == clipId; }),
                clips.end());
    return true;
}

bool Project::setNotes(int trackId, int clipId, std::vector<Note> notes) {
    Clip* clip = findClip(trackId, clipId);
    if (!clip) return false;
    notes.erase(std::remove_if(notes.begin(), notes.end(), [](const Note& n) {
                    return n.pitch < 0 || n.pitch > 127 || !(n.start >= 0.0 && n.start <= kMaxBeats) ||
                           !(n.length > 0.0 && n.length <= kMaxBeats);
                }),
                notes.end());
    clip->notes = std::move(notes);
    return true;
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
    for (const Clip& clip : track.clips) nextClipId_ = std::max(nextClipId_, clip.id + 1);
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
