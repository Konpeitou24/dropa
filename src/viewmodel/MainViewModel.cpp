#include <algorithm>
#include "MainViewModel.h"

#include <chrono>
#include <cmath>
#include <cstring>

#include "../core/Drums.h"
#include "../core/PathText.h"
#include "../core/PluginCatalog.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {
namespace {

json entry(const fs::path& path) {
    const fs::path name = path.has_filename() ? path.filename() : path;
    return {{"name", toUtf8(name)}, {"path", toUtf8(path)}};
}

// パンくずリスト用に、上の階層から順に並べる
json breadcrumbs(const fs::path& folder) {
    json parts = json::array();
    fs::path current = folder.root_path();
    if (!current.empty()) parts.push_back({{"name", toUtf8(folder.root_name().empty() ? current : folder.root_name())},
                                           {"path", toUtf8(current)}});
    for (const fs::path& part : folder.relative_path()) {
        if (part.empty()) continue;
        current /= part;
        parts.push_back(entry(current));
    }
    return parts;
}

constexpr std::size_t kMaxSampleValues = 48000 * 2 * 60;  // 左右あわせて60秒まで
constexpr char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string encodeBase64(const unsigned char* data, std::size_t size) {
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (std::size_t i = 0; i < size; i += 3) {
        const unsigned value = data[i] << 16 | (i + 1 < size ? data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += kBase64[value >> 18 & 63];
        out += kBase64[value >> 12 & 63];
        out += i + 1 < size ? kBase64[value >> 6 & 63] : '=';
        out += i + 2 < size ? kBase64[value & 63] : '=';
    }
    return out;
}

std::vector<unsigned char> decodeBase64(const std::string& text) {
    std::vector<unsigned char> out;
    out.reserve(text.size() / 4 * 3);
    unsigned value = 0;
    int bits = 0;
    for (const char c : text) {
        const char* found = c == '\0' ? nullptr : std::strchr(kBase64, c);
        if (!found) break;
        value = (value << 6 | static_cast<unsigned>(found - kBase64)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) out.push_back(static_cast<unsigned char>(value >> (bits -= 8)));
    }
    return out;
}

}  // namespace

void MainViewModel::setDrum(const json& r) {
    if (project_->setDrum(r.at("id").get<int>(), r.at("drum").get<bool>())) changed();
}

// pcm があれば読み込み、無ければ内蔵の音に戻す
void MainViewModel::setRows(const json& r) {
    if (project_->setRows(r.at("id").get<int>(), r.at("rows").get<std::vector<int>>())) changed();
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
    if (project_->splitDrums(r.at("id").get<int>(), groups)) changed();
}

// 画面での試し聞き用に、段の音を送る
void MainViewModel::publishPadAudio(const json& r) {
    const int id = r.at("id").get<int>(), pitch = r.at("pitch").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id) continue;
        const auto loaded = track.pads.find(pitch);
        const SamplePtr sample = loaded != track.pads.end() ? loaded->second : drums::builtin(pitch);
        if (!sample) return;
        view_.send(json{{"type", "padAudio"}, {"key", sample->id}, {"rate", sample->rate}, {"channels", sample->channels},
                        {"pcm", encodeBase64(reinterpret_cast<const unsigned char*>(sample->data.data()),
                                             sample->data.size() * sizeof(float))}}
                       .dump());
    }
}

// 標準の場所と、画面で足した場所を調べる
void MainViewModel::publishPlugins(const json& r) {
    std::vector<std::filesystem::path> folders = pluginFolders_;
    for (const json& folder : r.at("folders")) folders.push_back(fromUtf8(folder.get<std::string>()));
    const PluginScan scan = scanPlugins(folders);
    json plugins = json::array(), standard = json::array(), missing = json::array();
    for (const PluginFile& plugin : scan.plugins) {
        plugins.push_back({{"name", toUtf8(plugin.path.stem())}, {"path", toUtf8(plugin.path)}});
    }
    for (const auto& folder : pluginFolders_) standard.push_back(toUtf8(folder));
    for (const auto& folder : scan.missing) missing.push_back(toUtf8(folder));
    view_.send(json{{"type", "plugins"}, {"plugins", plugins}, {"standard", standard}, {"missing", missing}}.dump());
}

void MainViewModel::publishPickedFolder(const std::filesystem::path& folder) {
    view_.send(json{{"type", "pluginFolder"}, {"path", toUtf8(folder)}}.dump());
}

void MainViewModel::createProject(const json& message) {
    const std::string name = message.at("name").get<std::string>();
    if (!isValidFileName(name)) return publishError("create");
    if (!closeProject()) return publishState();

    Project project;
    project.name = name;
    project.setBpm(message.value("bpm", 120.0));
    project_ = store_.create(folder_ / fromUtf8(name + ".dropa"), project);
    if (project_) history_.reset(*project_);
    publishState();
    if (!project_) publishError("create");
}

void MainViewModel::openProject(const fs::path& file) {
    if (!closeProject()) return publishState();
    project_ = store_.open(file);
    if (project_) history_.reset(*project_);
    publishState();
    if (!project_) publishError("open");
}

void MainViewModel::createFolder(const std::string& name) {
    std::error_code error;
    if (!isValidFileName(name) || !fs::create_directory(folder_ / fromUtf8(name), error)) {
        return publishError("newFolder");
    }
    folder_ /= fromUtf8(name);
    publishFolder();
}

void MainViewModel::publishAll() {
    publishPlaces();
    publishFolder();
    publishState();
    publishTransport();
}

void MainViewModel::browse(const fs::path& target) {
    std::error_code error;
    if (!fs::is_directory(target, error)) return publishError("folder");
    folder_ = target;
    publishFolder();
}

void MainViewModel::goHome() {
    if (closeProject()) publishFolder();
    publishState();
}

void MainViewModel::setMetronome(bool on) {
    metronome_ = on;
    audio_.setClickEnabled(on);
    publishTransport();
}

void MainViewModel::addTrack() {
    project_->addInstrumentTrack();
    changed();
}

void MainViewModel::removeTrack(int id) {
    if (project_->removeTrack(id)) changed();
}

void MainViewModel::setBpm(double bpm) {
    const double before = project_->bpm;
    project_->setBpm(bpm);
    if (project_->bpm == before) return publishState();  // 変わらないなら履歴に残さない
    audio_.setBpm(project_->bpm);
    changed();
}

void MainViewModel::renameTrack(int id, const std::string& name) {
    if (project_->renameTrack(id, name)) changed();
}

bool MainViewModel::replaceNotes(const json& request) {
    std::vector<Note> notes;
    for (const json& item : request.at("notes")) {
        notes.push_back({item.at(0).get<int>(), item.at(1).get<double>(), item.at(2).get<double>(),
                         item.size() > 3 ? item.at(3).get<int>() : 0});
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

void MainViewModel::publishMeters() {
    const Levels levels = audio_.takeLevels();
    view_.send(json{{"type", "meters"}, {"tracks", levels.channels}, {"master", {levels.left, levels.right}}, {"wave", levels.wave}}.dump());
}

void MainViewModel::changed() {
    history_.record(*project_);
    apply();
}

void MainViewModel::restore(std::optional<Project> project) {
    if (!project) return;
    project_ = std::move(project);
    audio_.setBpm(project_->bpm);
    apply();
}

void MainViewModel::apply() {
    dirty_ = true;
    audio_.setNotes(schedule(*project_));
    audio_.setMix(mixdown(*project_));
    autoSaver_.schedule();
    publishState();
}

bool MainViewModel::save() {
    autoSaver_.cancel();
    if (!project_ || !dirty_) return true;
    try {
        saveFailed_ = !store_.save(*project_);
        if (saveFailed_) log_.write("save", "failed");
    } catch (const std::exception& error) {
        saveFailed_ = true;  // 落とさずに、後でもう一度試す
        log_.write("save", error.what());
    } catch (...) {
        saveFailed_ = true;
        log_.write("save", "unknown exception");
    }
    dirty_ = saveFailed_;
    if (saveFailed_) autoSaver_.schedule();  // 少し後でもう一度試す
    publishState();
    return !saveFailed_;
}

void MainViewModel::saveByUser() {
    const bool saved = save();
    view_.send(json{{"type", "notice"}, {"key", saved ? "notice.saved" : "error.save"}, {"failed", !saved}}.dump());
}

bool MainViewModel::closeProject() {
    if (!save()) return false;
    discardProject();
    return true;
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

void MainViewModel::discardProject() {
    stopPlayback();
    startBeat_ = 0.0;
    autoSaver_.cancel();
    project_.reset();
    history_.reset(Project{});
    dirty_ = saveFailed_ = false;
    store_.close();
}

void MainViewModel::publishState() {
    json state = {{"type", "state"}, {"project", nullptr}};
    if (project_) {
        json tracks = json::array();
        for (const Track& track : project_->tracks()) {
            json notes = json::array();
            for (const Note& note : track.notes) notes.push_back({note.pitch, note.start, note.length, note.chord});
            const ChannelStrip& s = track.strip;
            json pads = json::object();
            for (const auto& [pitch, sample] : track.pads) pads[std::to_string(pitch)] = {sample->id, sample->name};
            json ring = json::object();  // シンバルが鳴り続ける秒数(画面の余韻の帯)
            for (const int pitch : {46, 49, 51, 52, 55}) {
                if (!track.drum) break;
                const auto loaded = track.pads.find(pitch);
                const SamplePtr sample = loaded != track.pads.end() ? loaded->second : drums::builtin(pitch);
                if (sample) ring[std::to_string(pitch)] = drums::seconds(*sample);
            }
            tracks.push_back({{"drum", track.drum}, {"rows", track.rows}, {"pads", pads}, {"ring", ring}, {"id", track.id}, {"name", track.name}, {"notes", notes}, {"volume", s.volume},
                              {"pan", s.pan}, {"mute", s.mute}, {"solo", s.solo}, {"column", s.column}, {"row", s.row}});
        }
        state["project"] = {{"name", project_->name},
                            {"bpm", project_->bpm},
                            {"master", project_->master},
                            {"path", toUtf8(store_.currentFile())},
                            {"tracks", tracks},
                            {"dirty", dirty_},
                            {"saveFailed", saveFailed_}};
    }
    view_.send(state.dump());
}

void MainViewModel::publishFolder() {
    const FolderListing listing = listFolder(folder_);
    json folders = json::array(), projects = json::array();
    for (const fs::path& path : listing.folders) folders.push_back(entry(path));
    for (const fs::path& path : listing.projects) projects.push_back(entry(path));
    view_.send(json{{"type", "folder"},
                    {"path", toUtf8(folder_)},
                    {"parts", breadcrumbs(folder_)},
                    {"folders", folders},
                    {"projects", projects}}
                   .dump(-1, ' ', false, json::error_handler_t::replace));
}

void MainViewModel::publishPlaces() {
    json items = json::array();
    for (const Place& place : places_) {
        json item = {{"kind", place.kind}, {"path", toUtf8(place.path)}};
        if (!place.label.empty()) item["label"] = place.label;
        items.push_back(std::move(item));
    }
    view_.send(json{{"type", "places"}, {"places", items}}.dump());
}

void MainViewModel::publishInfo(const fs::path& file) {
    json message = {{"type", "info"}, {"path", toUtf8(file)}, {"ok", false}};
    if (const auto info = store_.inspect(file)) {
        message["ok"] = true;
        message["name"] = info->name;
        message["bpm"] = info->bpm;
        message["tracks"] = info->tracks;
        message["createdAt"] = info->createdAt;
        message["modifiedAt"] = info->modifiedAt;
        message["size"] = info->size;
    }
    view_.send(message.dump(-1, ' ', false, json::error_handler_t::replace));
}

void MainViewModel::recover() {
    if (playing_ && !audio_.isPlaying()) stopPlayback();
    publishTransport();
    publishState();
    publishError("unexpected");
}

void MainViewModel::publishError(const char* where) {
    log_.write("shown to user", where);
    view_.send(json{{"type", "error"}, {"where", where}}.dump());
}

}  // namespace dropa
