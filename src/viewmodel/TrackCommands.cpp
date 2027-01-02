// 曲の中身を変える命令(トラック・ノート・ドラム・ミキサー)
#include "MainViewModel.h"

#include "../core/TempoFinder.h"

#include <algorithm>
#include <cmath>

#include "../core/Base64.h"
#include "../core/Drums.h"

using nlohmann::json;

namespace dropa {
namespace {

constexpr std::size_t kMaxSampleValues = 48000 * 2 * 60;  // 左右あわせて60秒まで

}  // namespace

void MainViewModel::setDrum(const json& r) {
    if (project_->setDrum(r.at("id").get<int>(), r.at("drum").get<bool>())) changed();
}

void MainViewModel::setKnob808(const json& r) {
    tuned(project_->setKnob808(r.at("id").get<int>(), r.at("knob").get<int>(), r.at("value").get<double>()), r.value("commit", true));
}

void MainViewModel::setGuitar(const json& r) {
    if (project_->setGuitar(r.at("id").get<int>())) changed();
}

void MainViewModel::setGuitarKnob(const json& r) {
    tuned(project_->setGuitarKnob(r.at("id").get<int>(), r.at("knob").get<int>(), r.at("value").get<double>()), r.value("commit", true));
}

void MainViewModel::setBass808(const json& r) {
    if (project_->setBass808(r.at("id").get<int>(), r.at("bass808").get<bool>())) changed();
}

// pcm があれば読み込み、無ければ内蔵の音に戻す
void MainViewModel::setRows(const json& r) {
    if (project_->setRows(r.at("id").get<int>(), r.at("rows").get<std::vector<int>>())) changed();
}

void MainViewModel::renamePad(const json& r) {
    if (project_->renamePad(r.at("id").get<int>(), r.at("pitch").get<int>(), r.at("name").get<std::string>())) changed();
}

void MainViewModel::removePad(const json& r) {
    if (project_->removePad(r.at("id").get<int>(), r.at("pitch").get<int>(), r.at("rows").get<std::vector<int>>())) changed();
}

void MainViewModel::setSample(const json& r) {
    SamplePtr loaded;
    if (r.contains("pcm")) {
        const auto bytes = decodeBase64(r.at("pcm").get<std::string>());
        const std::size_t count = bytes.size() / sizeof(float);
        if (count == 0 || count > kMaxSampleValues) return publishError("sample");
        Sample sample;
        const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
        sample.id = "s" + std::to_string(stamp) + "-" + std::to_string(++sampleCount_);
        sample.name = r.value("name", "");
        sample.rate = std::clamp(r.value("rate", 48000), 8000, 192000);
        sample.channels = r.value("channels", 1) == 2 ? 2 : 1;
        sample.data.resize(count);
        std::memcpy(sample.data.data(), bytes.data(), count * sizeof(float));
        for (float& v : sample.data) v = std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f;  // 耳を守る
        loaded = std::make_shared<const Sample>(std::move(sample));
    }
    if (project_->setSample(r.at("id").get<int>(), r.at("pitch").get<int>(), std::move(loaded))) changed();
}

void MainViewModel::splitDrums(const json& r) {
    std::vector<std::pair<std::string, std::vector<int>>> groups;
    for (const json& g : r.at("groups")) groups.emplace_back(g.at("name").get<std::string>(), g.at("pitches").get<std::vector<int>>());
    capturePlugins();  // エフェクトの今のつまみを写してから分ける
    if (project_->splitDrums(r.at("id").get<int>(), groups)) changed();
}

void MainViewModel::addTrack() {
    project_->addInstrumentTrack();
    changed();
}

void MainViewModel::moveTrack(int id, int to) {
    if (project_->moveTrack(id, to)) changed();
}

void MainViewModel::removeTrack(int id) {
    if (project_->removeTrack(id)) changed();
}

void MainViewModel::moveTracks(const std::vector<int>& ids, int to) {
    bool moved = false;
    for (int id : ids) moved = project_->moveTrack(id, static_cast<int>(project_->tracks().size())) || moved;  // いったん末尾に並べる
    for (std::size_t i = 0; i < ids.size(); ++i) moved = project_->moveTrack(ids[i], to + static_cast<int>(i)) || moved;
    if (moved) changed();
}

void MainViewModel::removeTracks(const std::vector<int>& ids) {
    bool removed = false;
    for (int id : ids) removed = project_->removeTrack(id) || removed;
    if (removed) changed();
}

void MainViewModel::setBpm(double bpm, bool commit) {
    if (recordTrack_) return publishState();  // 途中で変えると、録った音の位置がずれる
    const double before = project_->bpm;
    project_->setBpm(bpm);
    if (project_->bpm != before) audio_.setBpm(project_->bpm);
    if (!commit) {
        live_ = live_ || project_->bpm != before;
        return;
    }
    if (project_->bpm == before && !live_) return publishState();  // 変わらないなら履歴に残さない
    changed();
}

// そのトラックの一番長い曲の速さを、プロジェクトの BPM にする。最初の拍が拍の線に乗るように、曲も少し動かす
void MainViewModel::syncTempo(int id) {
    if (recordTrack_) return publishState();
    const auto& tracks = project_->tracks();
    const auto track = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id == id; });
    if (track == tracks.end() || !track->audio || track->clips.empty()) return;
    const auto longest = std::max_element(track->clips.begin(), track->clips.end(), [](const Clip& a, const Clip& b) {
        return clipBeats(a, 120.0) < clipBeats(b, 120.0);
    });
    const auto guess = findTempo(*longest->sample);
    if (!guess) return publishError("tempo");
    const auto index = static_cast<std::size_t>(longest - track->clips.begin());
    const double lead = guess->firstBeat * guess->bpm / 60.0;  // 曲の頭から最初の拍まで
    double start = std::round(longest->start + lead) - lead;
    if (start < -1e-6) start += 1.0;
    const double before = project_->bpm, from = longest->start;
    setBpm(guess->bpm, false);
    project_->moveClip(id, index, std::max(0.0, start));
    if (project_->bpm == before && std::abs(std::max(0.0, start) - from) < 1e-6) return publishState();
    live_ = false;
    changed();
}

// {"list": [[拍, 半音], ...]}
void MainViewModel::setTranspose(const json& request) {
    std::vector<Transpose> list;
    for (const json& item : request.at("list")) list.push_back({item.at(0).get<double>(), item.at(1).get<int>()});
    if (project_->setTransposes(std::move(list))) changed();
}

// {"ids": [トラック, ...]}。見え方だけなので、取り消しの履歴には入れない
void MainViewModel::setPeek(const json& request) {
    store_.setPeek(request.at("ids").get<std::vector<int>>());
    dirty_ = true;
    autoSaver_.schedule();
}

void MainViewModel::renameTrack(int id, const std::string& name) {
    if (project_->renameTrack(id, name)) changed();
}

bool MainViewModel::replaceNotes(const json& request) {
    std::vector<Note> notes;
    for (const json& item : request.at("notes")) {
        notes.push_back({item.at(0).get<int>(), item.at(1).get<double>(), item.at(2).get<double>(),
                         item.size() > 3 ? item.at(3).get<int>() : 0,
                         item.size() > 4 ? item.at(4).get<int>() : kDefaultVelocity,
                         item.size() > 5 ? item.at(5).get<int>() : 0});
    }
    return project_->setNotes(request.at("track").get<int>(), request.at("from").get<double>(),
                              request.at("to").get<double>(), notes);
}

void MainViewModel::setNotes(const json& request) {
    if (replaceNotes(request)) changed();
}

// 複数のトラックにまたがる操作も、元に戻す時は1回で戻る
void MainViewModel::setRanges(const json& request) {
    bool any = false;
    for (const json& range : request.at("ranges")) any = replaceNotes(range) || any;
    if (any) changed();
}

void MainViewModel::setChannel(const json& r) {
    if (project_->setChannel(r.at("id").get<int>(), r.at("volume").get<double>(), r.at("pan").get<double>(),
                             r.at("mute").get<bool>(), r.at("solo").get<bool>())) {
        mixChanged(r.value("commit", true));
    }
}

void MainViewModel::setMaster(const json& r) {
    project_->setMaster(r.at("volume").get<double>());
    mixChanged(r.value("commit", true));
}

void MainViewModel::placeStrips(const json& request) {
    bool placed = false;
    for (const json& s : request.at("strips")) {
        placed |= project_->placeStrip(s.at(0).get<int>(), s.at(1).get<int>(), s.at(2).get<int>());
    }
    if (placed) changed();
}

void MainViewModel::mixChanged(bool commit) {
    if (commit) return changed();
    audio_.setMix(mixdown(*project_));
}

}  // namespace dropa
