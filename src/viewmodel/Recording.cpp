// 録音: 再生しながら入力を取り込み、止めたらオーディオトラックに置く
#include "MainViewModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>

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

// フォーカスした範囲の録音を、消す・写す・置く・複製する
void MainViewModel::editClips(const json& r) {
    if (recordTrack_) return;
    const std::string op = r.at("op").get<std::string>();
    const int id = r.at("id").get<int>();
    const double from = std::clamp(r.at("from").get<double>(), 0.0, 100000.0);
    const double to = std::clamp(r.value("to", from), 0.0, 100000.0);
    bool done = false;
    if (op == "erase") {
        done = project_->eraseRange(id, from, to);
    } else if (op == "copy") {
        clipboard_ = project_->copyRange(id, from, to);
        clipboardSpan_ = to - from;
    } else if (op == "paste") {
        done = project_->pasteClips(id, from, clipboardSpan_, clipboard_);
    } else if (op == "duplicate") {
        done = project_->pasteClips(id, to, to - from, project_->copyRange(id, from, to));
    }
    if (done) changed();
}

// 録音1つ分の音程を、画面へ渡す。寄せ先のキーは、その塊の頭の移調に合わせる
void MainViewModel::publishPitch(const json& r) {
    const int id = r.at("id").get<int>(), index = r.at("index").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id || index < 0 || index >= static_cast<int>(track.clips.size())) continue;
        const Clip& clip = track.clips[index];
        const PitchTrack found = analyzePitch(clip.source ? *clip.source : *clip.sample);
        json notes = json::array();
        for (std::size_t i = 0; i < found.notes.size(); ++i) {
            const PitchNote& n = found.notes[i];
            Tune tune{static_cast<int>(i), 0.0f, 0.0f, 0.0f, keyAt(clip, n)};
            for (const Tune& t : clip.tunes) {
                if (t.note == tune.note) tune = t;
            }
            notes.push_back({{"from", n.from}, {"to", n.to}, {"center", n.center}, {"shift", tune.shift},
                             {"correct", tune.correct}, {"flat", tune.flat}, {"smooth", tune.smooth},
                             {"key", tune.key}});
        }
        view_.send(json{{"type", "pitch"}, {"id", id}, {"index", index}, {"sample", clip.sample->id}, {"hop", PitchTrack::kHop},
                        {"pitch", found.pitch}, {"notes", notes}}.dump());
    }
}

void MainViewModel::setTune(const json& r) {
    if (recordTrack_) return;
    const int id = r.at("id").get<int>(), index = r.at("index").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id || index < 0 || index >= static_cast<int>(track.clips.size())) continue;
        const Clip& clip = track.clips[index];
        const PitchTrack found = analyzePitch(clip.source ? *clip.source : *clip.sample);
        std::vector<Tune> tunes;
        for (const json& t : r.at("tunes")) {
            const int note = t.at("note").get<int>();
            if (note < 0 || note >= static_cast<int>(found.notes.size())) continue;
            tunes.push_back({note, std::clamp(t.value("shift", 0.0f), -24.0f, 24.0f), std::clamp(t.value("correct", 0.0f), 0.0f, 1.0f),
                             std::clamp(t.value("flat", 0.0f), 0.0f, 1.0f), keyAt(clip, found.notes[note]),
                             std::clamp(t.value("smooth", 0.0f), 0.0f, 1.0f)});
        }
        if (project_->tuneClip(id, index, std::move(tunes))) changed();
        return publishPitch(r);
    }
}

int MainViewModel::keyAt(const Clip& clip, const PitchNote& note) const {
    const double beat = clip.start + note.from * PitchTrack::kHop * project_->bpm / 60.0;
    return ((project_->transposeAt(beat) % 12) + 12) % 12;
}

// もう一度呼べば止まる。選んでいるトラックに録る(勝手には増やさない)。
// 録音のトラックなら音を、ほかのトラックなら鍵盤の演奏を録る
void MainViewModel::toggleRecord(const json& r) {
    if (recordTrack_) return stopPlayback();
    const int picked = r.value("id", 0);
    const Track* target = nullptr;
    for (const Track& track : project_->tracks()) {
        if (track.id == picked) target = &track;
    }
    if (!target || target->automation) return;
    const bool sound = target->audio;
    const bool wasPlaying = playing_;
    // 止まっている時は数えてから始める。再生中なら、そのまま録り始める
    const int count = wasPlaying ? 0 : std::clamp(r.value("count", 0), 0, 16);
    if (!playing_) {
        audio_.countIn(count);
        togglePlay();
        audio_.countIn(0);
    }
    if (!playing_) return;
    audio_.setLoop(0.0, 0.0);
    if (sound && !audio_.startRecording()) {
        audio_.setLoop(loopFrom_, loopTo_);
        if (!wasPlaying) stopPlayback();
        return publishError("record");
    }
    recordTrack_ = picked;
    midiTake_ = !sound;
    takeStart_ = count ? startBeat_ : audio_.position();
    played_.clear();
    held_.clear();
    publishRecording();
}

void MainViewModel::midiNote(const json& r) {
    if (!recordTrack_ || !midiTake_) return;
    // 数えの4拍目からは録る(走って入った音を欠かさない)。それより前の音は録らない
    if (r.value("on", false) && audio_.countRemaining() > 1.0) return;
    const int pitch = std::clamp(r.at("pitch").get<int>(), 0, 127);
    finishNote(pitch);  // 離したことが届かないまま、もう一度押された時も
    if (r.value("on", false)) held_.push_back({pitch, audio_.position(), 0.0, 0, std::clamp(r.value("velocity", 100), 1, 127)});
    publishRecording();
}

void MainViewModel::finishNote(int pitch) {
    const auto found = std::find_if(held_.begin(), held_.end(), [&](const Note& n) { return n.pitch == pitch; });
    if (found == held_.end()) return;
    Note note = *found;
    held_.erase(found);
    note.length = std::max(0.0625, audio_.position() - note.start);
    played_.push_back(note);
}

void MainViewModel::publishRecording() {
    if (recordTrack_ && midiTake_) {
        const double now = audio_.position();
        json notes = json::array();
        for (const Note& n : played_) notes.push_back(json::array({n.pitch, n.start, n.length}));
        for (const Note& n : held_) notes.push_back(json::array({n.pitch, n.start, std::max(0.0625, now - n.start)}));
        return view_.send(json{{"type", "recording"}, {"on", true}, {"midi", true}, {"track", recordTrack_}, {"start", takeStart_},
                               {"now", now}, {"notes", notes}}.dump());
    }
    const Progress progress = recordTrack_ ? audio_.recordingProgress() : Progress{};
    view_.send(json{{"type", "recording"}, {"on", recordTrack_ != 0}, {"track", recordTrack_}, {"start", progress.start},
                    {"seconds", progress.seconds}, {"peaks", progress.peaks}}
                   .dump());
    if (progress.seconds >= Recorder::kMaxSeconds) stopPlayback();  // 長さの上限
}

// 弾いた音は聞こえた高さなので、移調の分を戻して置く。ドラムは段の区切り(1/16)に寄せる
void MainViewModel::finishPlaying(int id) {
    while (!held_.empty()) finishNote(held_.front().pitch);
    std::vector<Note> notes;
    notes.swap(played_);
    if (!project_) return;
    for (const Track& track : project_->tracks()) {
        if (track.id != id) continue;
        for (Note& n : notes) {
            if (track.drum) {
                n.start = std::round(n.start * 4.0) / 4.0;
                n.length = 0.25;
            } else {
                n.pitch = std::clamp(n.pitch - project_->transposeAt(n.start), 0, 127);
            }
        }
    }
    if (project_->addNotes(id, notes)) changed();
}

void MainViewModel::finishRecording() {
    if (!recordTrack_) return;
    const int id = recordTrack_;
    recordTrack_ = 0;
    if (midiTake_) {
        midiTake_ = false;
        audio_.setLoop(loopFrom_, loopTo_);
        publishRecording();
        return finishPlaying(id);
    }
    Take take = audio_.stopRecording();
    if (project_) trimLead(take, takeStart_, project_->bpm);
    audio_.setLoop(loopFrom_, loopTo_);
    publishRecording();
    const std::size_t shortest = static_cast<std::size_t>(take.rate / 20) * take.channels;
    if (!project_ || take.start < 0.0 || take.data.size() < shortest) return;  // 一瞬だけなら置かない
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    Sample sample{"r" + std::to_string(stamp) + "-" + std::to_string(++sampleCount_), "", take.rate, take.channels,
                  std::move(take.data)};
    Clip clip{take.start, std::make_shared<const Sample>(std::move(sample)), nullptr, {}};
    if (!project_->addClip(id, clip)) project_->addClip(project_->addAudioTrack().id, clip);  // トラックが消えていた
    changed();
}

}  // namespace dropa
