// 再生と停止
#include "../core/GuitarPlay.h"
#include <algorithm>

#include "../core/Drums.h"
#include "../core/PadShape.h"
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

void MainViewModel::publishWaves() {
    const std::vector<TrackWave> waves = audio_.takeWaves();
    if (waves.empty()) return;
    json tracks = json::array();
    for (const TrackWave& wave : waves) {
        json set = json::array();
        for (const auto& [bar, peaks] : wave.set) {
            set.push_back(json::array({bar, peaks ? json(*peaks) : json(nullptr)}));
        }
        tracks.push_back({{"id", wave.track}, {"bars", wave.bars}, {"set", std::move(set)}});
    }
    view_.send(json{{"type", "waves"}, {"tracks", std::move(tracks)}}.dump());
}

void MainViewModel::setCache(const nlohmann::json& r) {
    const double gigabytes = std::clamp(r.value("capGb", 5.0), 1.0, 500.0);
    audio_.setCacheOptions(r.value("everyTrack", false), static_cast<std::uint64_t>(gigabytes * 1024 * 1024 * 1024),
                           std::clamp(r.value("waitSeconds", 3.0), 1.0, 60.0));
}

void MainViewModel::publishCacheUsage() {
    view_.send(json{{"type", "cacheUsage"}, {"bytes", audio_.cacheBytes()}}.dump());
}

namespace {
nlohmann::json places(const std::vector<AudioPlace>& list) {
    nlohmann::json out = nlohmann::json::array();
    for (const AudioPlace& place : list) out.push_back({{"id", place.id}, {"name", place.name}});
    return out;
}
}  // namespace

void MainViewModel::listAudio(const nlohmann::json& r) {
    const std::string mode = r.value("mode", "shared");
    const AudioStatus found = audio_.audioDevices(mode);
    view_.send(nlohmann::json{{"type", "audioDevices"}, {"mode", mode}, {"outputs", places(found.outputs)},
                              {"inputs", places(found.inputs)}}
                   .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

void MainViewModel::setAudio(const nlohmann::json& r) {
    AudioConfig config;
    config.mode = r.value("mode", "shared");
    config.device = r.value("device", "");
    config.input = r.value("input", "");
    config.rate = std::clamp(r.value("rate", 0), 0, 384000);
    config.frames = std::clamp(r.value("frames", 0), 0, 16384);
    const bool probe = r.value("probe", false);
    if (playing_) stopPlayback();
    const AudioStatus status = audio_.setAudio(config, probe);
    if (!probe) return;
    view_.send(json{{"type", "audio"}, {"ok", status.ok}, {"mode", config.mode}, {"device", status.device}, {"rate", status.rate},
                    {"frames", status.frames}, {"latency", status.latencyMs}, {"inputLatency", status.inputLatencyMs},
                    {"rates", status.rates}, {"sizes", status.sizes}, {"outputs", places(status.outputs)},
                    {"inputs", places(status.inputs)}}
                   .dump(-1, ' ', false, json::error_handler_t::replace));  // ドライバ名が UTF-8 でなくても送る
}

void MainViewModel::testSound() {
    Mix mix;
    mix.channels.push_back({0, 1.0f, 1.0f});
    audio_.audition({0.0, 0.0, 72, 0}, 0.5, std::move(mix));
}

void MainViewModel::loadAudio() {
    audio_.resetWaves();
    syncPlugins();
    if (!project_) return audio_.setNotes({});
    audio_.setBpm(project_->bpm);
    audio_.setNotes(schedule(*project_));
}

void MainViewModel::togglePlay() {
    if (playing_) return stopPlayback();
    audio_.setBpm(project_->bpm);
    audio_.setClickEnabled(metronome_);
    refreshReaders();
    audio_.setNotes(schedule(*project_));
    audio_.setMix(mixdown(*project_));
    playing_ = audio_.play(startBeat_);
    sentBeat_ = -1;
    publishTransport();
    if (!playing_) publishError("audio");
}

void MainViewModel::setLoop(double from, double to) {
    loopFrom_ = std::clamp(from, 0.0, 100000.0);
    loopTo_ = std::clamp(to, 0.0, 100000.0);
    if (!recordTrack_) audio_.setLoop(loopFrom_, loopTo_);
}

void MainViewModel::seek(double beat) {
    finishRecording();
    startBeat_ = std::clamp(beat, 0.0, 100000.0);
    if (!playing_) return publishTransport();
    audio_.stop();  // 鳴っている音を切って、移した先から鳴らし直す
    playing_ = false;
    togglePlay();
}

void MainViewModel::stopPlayback() {
    finishRecording();
    if (!playing_) return;
    audio_.stop();
    playing_ = false;
    publishTransport();
}

void MainViewModel::panic() {
    stopPlayback();
    audio_.silence();
}

void MainViewModel::tick() {
    if (export_) return stepExport();
    publishWaves();
    publishUpdate();
    if (plugins_ && plugins_->takeFound()) sendPluginList();
    if (!playing_) return;
    if (!audio_.isPlaying()) {  // 出力先が抜けたなど
        stopPlayback();
        return publishError("audio");
    }
    if (audio_.timedOut()) {  // 音の準備が間に合わない。裏で作るのは続く
        stopPlayback();
        return publishError("slow");
    }
    publishMeters();
    if (recordTrack_) {
        if (!midiTake_ && !audio_.recording()) {  // 入力が抜けたなど
            finishRecording();
            return publishError("record");
        }
        publishRecording();
    }
    if (audio_.beat() != sentBeat_ || audio_.loading() != sentLoading_ ||
        static_cast<int>(std::ceil(audio_.countRemaining())) != sentCount_) publishTransport();  // 変わった時だけ送る
}

void MainViewModel::publishTransport() {
    sentBeat_ = playing_ ? audio_.beat() : static_cast<long long>(startBeat_);
    sentLoading_ = playing_ ? audio_.loading() : -1;
    sentCount_ = playing_ ? static_cast<int>(std::ceil(audio_.countRemaining())) : 0;
    view_.send(json{{"type", "transport"}, {"playing", playing_}, {"loading", sentLoading_}, {"metronome", metronome_}, {"beat", sentBeat_}, {"count", sentCount_}}.dump());
}

// 打ち込み中の試し聞き。再生と同じ音源・同じ音量で鳴らす(ミュートとソロは効かせない)
void MainViewModel::audition(const nlohmann::json& r) {
    const int id = r.value("id", 0);
    PlayNote note{0.0, 0.0, std::clamp(r.at("pitch").get<int>(), 0, 127), id};
    note.velocity = std::clamp(r.value("velocity", 100), 1, 127) / 127.0f;
    double seconds = 0.25;
    Mix mix;
    mix.master = static_cast<float>(project_->master);
    mix.inserts = project_->inserts;
    mix.sends = project_->sends;
    for (const Track& track : project_->tracks()) {
        if (track.id != id) continue;
        if (track.drum) {
            if (!drums::isPad(note.pitch)) return;
            note.sample = drums::padSound(track, note.pitch);
            if (!note.sample) return;
        } else if (track.plugin) {
            seconds = 0.4;
        } else if (track.guitar) {
            note.guitar = true;
            constexpr int open[6] = {40, 45, 50, 55, 59, 64};
            if (note.pitch < 36) {  // 役目の段: 弦の段は開放弦で聞かせ、ほかは鳴らさない
                constexpr int keys[6] = {24, 26, 28, 29, 31, 33};
                const auto* found = std::find(std::begin(keys), std::end(keys), note.pitch);
                if (found == std::end(keys)) return;
                note.pitch = open[found - std::begin(keys)];
            }
            while (note.pitch < open[0]) note.pitch += 12;
            while (note.pitch > open[5] + 22) note.pitch -= 12;
            for (int s = 0; s < 6; ++s) if (note.pitch >= open[s]) note.string = s;
            seconds = 0.6;
        } else if (track.bass808) {
            note.bass808 = true;
            note.knobs808 = track.knobs808;
            seconds = 0.5;
        }
        const ChannelStrip& s = track.strip;
        mix.channels.push_back({id, static_cast<float>(s.volume * std::min(1.0, 1.0 - s.pan)),
                                static_cast<float>(s.volume * std::min(1.0, 1.0 + s.pan)), track.inserts, sendAmounts(*project_, track)});
    }
    // ギターのコードは、打ち込んだ重ね方ではなく、押さえた形の弦を鳴らす
    if (note.guitar && r.contains("chord")) {
        const auto shapes = guitarShapes(r.at("chord").get<std::vector<int>>());
        if (!shapes.empty()) {
            constexpr int open[6] = {40, 45, 50, 55, 59, 64};
            for (int s = 0; s < 6; ++s) {
                if (shapes[0][static_cast<std::size_t>(s)] < 0) continue;
                note.string = s;
                note.pitch = open[s] + shapes[0][static_cast<std::size_t>(s)];
                audio_.audition(note, seconds, mix);
            }
            return;
        }
    }
    audio_.audition(note, seconds, std::move(mix));
}

}  // namespace dropa
