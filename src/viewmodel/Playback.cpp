// 再生と停止
#include "MainViewModel.h"

#include <algorithm>
#include <cmath>

using nlohmann::json;

namespace dropa {

void MainViewModel::setMetronome(bool on) {
    metronome_ = on;
    audio_.setClickEnabled(on);
    publishTransport();
}

void MainViewModel::publishMeters() {
    const Levels levels = audio_.takeLevels();
    view_.send(json{{"type", "meters"}, {"tracks", levels.channels}, {"master", {levels.left, levels.right}}, {"wave", levels.wave},
                    {"truePeak", {{"tracks", levels.channelsTrue}, {"master", {levels.leftTrue, levels.rightTrue}}}}}.dump());
}

void MainViewModel::togglePlay() {
    if (playing_) return stopPlayback();
    audio_.setBpm(project_->bpm);
    audio_.setClickEnabled(metronome_);
    audio_.setNotes(schedule(*project_));
    audio_.setMix(mixdown(*project_));
    playing_ = audio_.play(startBeat_);
    sentBeat_ = -1;
    publishTransport();
    if (!playing_) publishError("audio");
}

void MainViewModel::seek(double beat) {
    startBeat_ = std::clamp(beat, 0.0, 100000.0);
    if (!playing_) return publishTransport();
    audio_.stop();  // 鳴っている音を切って、移した先から鳴らし直す
    playing_ = false;
    togglePlay();
}

void MainViewModel::stopPlayback() {
    if (!playing_) return;
    audio_.stop();
    playing_ = false;
    publishTransport();
}

void MainViewModel::tick() {
    if (!playing_) return;
    if (!audio_.isPlaying()) {  // 出力先が抜けたなど
        stopPlayback();
        return publishError("audio");
    }
    publishMeters();
    if (audio_.beat() != sentBeat_) publishTransport();  // 拍が変わった時だけ送る
}

void MainViewModel::publishTransport() {
    sentBeat_ = playing_ ? audio_.beat() : static_cast<long long>(startBeat_);
    view_.send(json{{"type", "transport"}, {"playing", playing_}, {"metronome", metronome_}, {"beat", sentBeat_}}.dump());
}

}  // namespace dropa
