// 録音: 再生しながら入力を取り込み、止めたらオーディオトラックに置く
#include "MainViewModel.h"

#include <algorithm>
#include <chrono>

#include "../core/Recorder.h"

using nlohmann::json;

namespace dropa {

void MainViewModel::addAudioTrack() {
    project_->addAudioTrack();
    changed();
}

void MainViewModel::setAudioTrack(const json& r) {
    if (project_->setAudioTrack(r.at("id").get<int>())) changed();
}

// もう一度呼べば止まる。選んでいるオーディオトラックに録る。違えば新しく作る(前の録音を消さない)
void MainViewModel::toggleRecord(const json& r) {
    if (recordTrack_) return stopPlayback();
    const bool wasPlaying = playing_;
    if (!playing_) togglePlay();
    if (!playing_) return;
    audio_.setLoop(0.0, 0.0);
    if (!audio_.startRecording()) {
        audio_.setLoop(loopFrom_, loopTo_);
        if (!wasPlaying) stopPlayback();
        return publishError("record");
    }
    const int picked = r.value("id", 0);
    int target = 0;
    for (const Track& track : project_->tracks()) {
        if (track.audio && track.id == picked) target = track.id;
    }
    if (!target) {
        target = project_->addAudioTrack().id;
        changed();
    }
    recordTrack_ = target;
    publishRecording();
}

void MainViewModel::publishRecording() {
    const Progress progress = recordTrack_ ? audio_.recordingProgress() : Progress{};
    view_.send(json{{"type", "recording"}, {"on", recordTrack_ != 0}, {"track", recordTrack_}, {"start", progress.start},
                    {"seconds", progress.seconds}, {"peaks", progress.peaks}}
                   .dump());
    if (progress.seconds >= Recorder::kMaxSeconds) stopPlayback();  // 長さの上限
}

void MainViewModel::finishRecording() {
    if (!recordTrack_) return;
    const int id = recordTrack_;
    recordTrack_ = 0;
    Take take = audio_.stopRecording();
    audio_.setLoop(loopFrom_, loopTo_);
    publishRecording();
    const std::size_t shortest = static_cast<std::size_t>(take.rate / 20) * take.channels;
    if (!project_ || take.start < 0.0 || take.data.size() < shortest) return;  // 一瞬だけなら置かない
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    Sample sample{"r" + std::to_string(stamp) + "-" + std::to_string(++sampleCount_), "", take.rate, take.channels,
                  std::move(take.data)};
    Clip clip{take.start, std::make_shared<const Sample>(std::move(sample))};
    if (!project_->addClip(id, clip)) project_->addClip(project_->addAudioTrack().id, clip);  // トラックが消えていた
    changed();
}

}  // namespace dropa
