// 画面へ状態を送る
#include "MainViewModel.h"

#include <algorithm>

#include "../core/Base64.h"
#include <cmath>

#include "../core/Bass808.h"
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

}  // namespace

// 808ベースの試し聞き。再生と同じ回路で短く作って送る
void MainViewModel::send808(const Track& track, int pitch, const std::string& key) {
    constexpr int kRate = 48000;
    Bass808 bass;
    bass.start(440.0 * std::pow(2.0, (pitch - 69) / 12.0), kRate, track.knobs808);
    std::vector<float> data(kRate * 7 / 10);
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = 0.6f * bass.next(i < kRate / 2);
    view_.send(json{{"type", "padAudio"}, {"key", key}, {"rate", kRate}, {"channels", 1},
                    {"pcm", encodeBase64(reinterpret_cast<const unsigned char*>(data.data()), data.size() * sizeof(float))}}
                   .dump());
}

// 画面での試し聞き用に、段の音を送る
void MainViewModel::publishPadAudio(const json& r) {
    const int id = r.at("id").get<int>(), pitch = r.at("pitch").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id) continue;
        if (!track.drum) {
            if (track.bass808) send808(track, pitch, r.value("key", ""));
            return;
        }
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

void MainViewModel::publishAll() {
    publishPlaces();
    publishFolder();
    publishState();
    publishTransport();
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
            json names = json::object();
            for (const auto& [pitch, name] : track.padNames) names[std::to_string(pitch)] = name;
            json ring = json::object();  // シンバルが鳴り続ける秒数(画面の余韻の帯)
            for (const int pitch : {46, 49, 51, 52, 55}) {
                if (!track.drum) break;
                const auto loaded = track.pads.find(pitch);
                const SamplePtr sample = loaded != track.pads.end() ? loaded->second : drums::builtin(pitch);
                if (sample) ring[std::to_string(pitch)] = drums::seconds(*sample);
            }
            tracks.push_back({{"drum", track.drum}, {"bass808", track.bass808}, {"knobs808", track.knobs808}, {"rows", track.rows}, {"padNames", names}, {"pads", pads}, {"ring", ring}, {"id", track.id}, {"name", track.name}, {"notes", notes}, {"volume", s.volume},
                              {"pan", s.pan}, {"mute", s.mute}, {"solo", s.solo}, {"column", s.column}, {"row", s.row}});
        }
        json transposes = json::array();
        for (const Transpose& t : project_->transposes()) transposes.push_back({t.beat, t.semitones});
        state["project"] = {{"name", project_->name},
                            {"transpose", transposes},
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

void MainViewModel::publishError(const char* where) {
    log_.write("shown to user", where);
    view_.send(json{{"type", "error"}, {"where", where}}.dump());
}

}  // namespace dropa
