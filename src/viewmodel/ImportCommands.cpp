// ほかの DAW の曲を開く、曲のファイルを音声のトラックに置く
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "../core/Base64.h"
#include "../core/CakewalkImport.h"
#include "../core/CakewalkReader.h"
#include "../core/PathText.h"
#include "MainViewModel.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {

// 元のファイルは変えない。隣に新しい .dropa を作り、同じ名前があれば「名前_1」にする
void MainViewModel::importCakewalk(const fs::path& file) {
    if (!closeProject()) return publishState();
    const auto imported = cakewalk::import(file);
    if (imported) {
        const std::string stem = toUtf8(file.stem());
        fs::path target = file.parent_path() / fromUtf8(stem + ".dropa");
        std::error_code error;
        for (int number = 1; fs::exists(target, error); ++number) {
            target = file.parent_path() / fromUtf8(stem + "_" + std::to_string(number) + ".dropa");
        }
        project_ = store_.create(target, imported->project);
    }
    if (project_) history_.reset(*project_);
    syncPlugins();
    publishState();
    loadAudio();
    if (!project_) publishError("open");
    else if (imported->lostSound) publishError("lostImport");
}

void MainViewModel::publishCakewalkInfo(const fs::path& file) {
    json message = {{"type", "info"}, {"path", toUtf8(file)}, {"ok", false}};
    if (const auto song = cakewalk::read(file)) {
        std::error_code error;
        message["ok"] = true;
        message["name"] = toUtf8(file.stem());
        message["bpm"] = song->bpm;
        message["tracks"] = song->tracks.size();
        message["size"] = fs::file_size(file, error);
    }
    view_.send(message.dump(-1, ' ', false, json::error_handler_t::replace));
}

// 大きいので何回かに分けて届く。そろったら、指定の音声トラックの空いている所か、新しいトラックに置く
void MainViewModel::importAudio(const json& r) {
    constexpr std::size_t kMaxValues = 48000 * 2 * 1800;  // 左右で30分まで
    const std::size_t total = r.at("total").get<std::size_t>(), offset = r.at("offset").get<std::size_t>();
    if (offset == 0) {
        incoming_.clear();
        if (!project_ || total == 0 || total > kMaxValues) return publishError("sample");
        incoming_.reserve(total);
    }
    const auto bytes = decodeBase64(r.at("pcm").get<std::string>());
    const std::size_t count = bytes.size() / sizeof(float);
    if (!project_ || count == 0 || offset != incoming_.size() || offset + count > total) {
        incoming_ = {};  // 抜けや食い違いがある分は捨てる
        return;
    }
    incoming_.resize(offset + count);
    std::memcpy(incoming_.data() + offset, bytes.data(), count * sizeof(float));
    if (incoming_.size() < total) return;

    for (float& v : incoming_) v = std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f;  // 耳を守る
    const std::string name = r.value("name", "");
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    Sample sample{"a" + std::to_string(stamp) + "-" + std::to_string(++sampleCount_), name,
                  std::clamp(r.value("rate", 48000), 8000, 192000), r.value("channels", 1) == 2 ? 2 : 1,
                  std::move(incoming_)};
    incoming_ = {};
    Clip clip{std::clamp(r.value("beat", 0.0), 0.0, 100000.0), std::make_shared<const Sample>(std::move(sample)), nullptr, {}};
    const double end = clip.start + clipBeats(clip, project_->bpm);
    int id = r.value("track", 0);
    const auto free = [&](const Track& t) {  // 落とした先に、重なる録音が無い
        return t.id == id && t.audio && std::none_of(t.clips.begin(), t.clips.end(), [&](const Clip& c) {
                   return c.start < end && c.start + clipBeats(c, project_->bpm) > clip.start;
               });
    };
    if (std::none_of(project_->tracks().begin(), project_->tracks().end(), free)) {
        id = project_->addAudioTrack().id;
        project_->renameTrack(id, name);
    }
    if (project_->addClip(id, std::move(clip))) changed();
}

void MainViewModel::dropFolders(const std::vector<std::string>& paths) {
    json made = json::array();
    bool failed = paths.empty();
    for (const std::string& path : paths) {
        const fs::path target = copyFolder(fromUtf8(path), folder_);
        if (target.empty()) failed = true;
        else made.push_back(toUtf8(target));
    }
    publishFolder();
    view_.send(json{{"type", "copied"}, {"paths", made}}.dump(-1, ' ', false, json::error_handler_t::replace));
    if (failed) publishError("drop");
}

// ミュートしていない音声トラックの、一番長い曲を聞き取る。短い録音(20秒未満)は曲とみなさない
void MainViewModel::publishAudioChords() {
    const Clip* song = nullptr;
    double longest = 20.0;  // 秒
    if (project_)
        for (const Track& track : project_->tracks()) {
            if (!track.audio || track.strip.mute) continue;
            for (const Clip& clip : track.clips) {
                const double seconds = clipBeats(clip, 60.0);
                if (seconds >= longest) song = &clip, longest = seconds;
            }
        }
    json beats = json::array();
    if (song) {
        if (heard_.first != song->sample->id) heard_ = {song->sample->id, analyzeNotes(*song->sample)};
        for (const BeatChord& c : chordsPerBeat(heard_.second, song->start, project_->bpm)) beats.push_back({c.beat, c.bass, c.mask});
    }
    std::string message = json{{"type", "audioChords"}, {"beats", beats}}.dump();
    if (message == chordsSent_ || (chordsSent_.empty() && beats.empty())) return;
    chordsSent_ = message;
    view_.send(message);
}

void MainViewModel::detectKey(int id) {
    if (!project_ || recordTrack_) return;
    const Clip* song = nullptr;
    for (const Track& track : project_->tracks()) {
        if (track.id != id || !track.audio) continue;
        for (const Clip& clip : track.clips)
            if (!song || clipBeats(clip, 60.0) > clipBeats(*song, 60.0)) song = &clip;
    }
    if (!song) return;
    const auto keys = findKey(heard_.first == song->sample->id ? heard_.second : analyzeNotes(*song->sample));
    if (keys.empty()) return publishError("key");
    json list = json::array();
    for (const KeyGuess& key : keys) list.push_back({key.major, key.minor});
    view_.send(json{{"type", "songKey"}, {"id", id}, {"keys", list}}.dump());
}

}  // namespace dropa
