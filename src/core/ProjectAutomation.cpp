// Project のうち、オートメーショントラックと出力先
#include <algorithm>

#include "Project.h"

namespace dropa {
namespace {
constexpr double kLastBeat = 100000.0;  // これより後ろの点は受けない
}

bool Project::setAutomation(int id) {
    Track* track = findTrack(id);
    if (!track || track->automation) return false;
    track->automation = true;
    track->audio = track->drum = track->bass808 = track->guitar = false;
    track->plugin.reset();
    track->output = 0;
    track->number = 0;
    assignNumbers();
    return true;
}

// 音源に戻すトラックは、出力先にしていたトラックをマスターへ戻す
bool Project::leaveAutomation(Track& track) {
    if (!track.automation) return false;
    track.automation = false;
    track.points.clear();
    detachOutputs(track.id);
    return true;
}

void Project::detachOutputs(int id) {
    for (Track& track : tracks_) {
        if (track.output == id) track.output = 0;
    }
}

bool Project::setPoints(int id, std::vector<AutoPoint> points) {
    Track* track = findTrack(id);
    if (!track || !track->automation) return false;
    points.erase(std::remove_if(points.begin(), points.end(),
                                [](const AutoPoint& p) { return !(p.beat >= 0.0 && p.beat <= kLastBeat && p.value >= 0.0); }),
                 points.end());
    for (AutoPoint& p : points) p.value = (std::min)(p.value, 2.0);
    std::stable_sort(points.begin(), points.end(), [](const AutoPoint& a, const AutoPoint& b) { return a.beat < b.beat; });
    if (points == track->points) return false;
    track->points = std::move(points);
    return true;
}

bool Project::setOutput(int id, int target) {
    Track* track = findTrack(id);
    if (!track || track->automation || track->output == target) return false;
    if (target != 0) {
        const Track* to = findTrack(target);
        if (!to || !to->automation) return false;
    }
    track->output = target;
    return true;
}

const std::vector<AutoPoint>* Project::pointsFor(const Track& track) const {
    for (const Track& other : tracks_) {
        if (other.id == track.output && other.automation) return &other.points;
    }
    return nullptr;
}

}  // namespace dropa
