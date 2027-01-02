// 画面へ状態を送る
#include <functional>
#include "MainViewModel.h"

#include <algorithm>

#include <cmath>

#include "../core/CakewalkImport.h"
#include "../core/Drums.h"
#include "../core/GuitarPlay.h"
#include "../core/PathText.h"

namespace fs = std::filesystem;

using nlohmann::json;

namespace dropa {
namespace {

json entry(const fs::path& path) {
    const fs::path name = path.has_filename() ? path.filename() : path;
    return {{"name", toUtf8(name)}, {"path", toUtf8(path)}};
}

// パンくずリスト用に、上の階層から順に並べる
json effects(const std::vector<Effect>& list, const std::function<bool(int)>& loaded) {
    json out = json::array();
    for (const Effect& e : list) {
        const json item = {{"id", e.id}, {"type", e.plugin->classId == kGainClassId ? "gain" : "vst3"}, {"on", e.on},
                           {"name", e.plugin->name}, {"missing", !loaded(e.id)}};
        out.push_back(item);
    }
    return out;
}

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

void MainViewModel::publishPickedFolder(const std::filesystem::path& folder) {
    view_.send(json{{"type", "pluginFolder"}, {"path", toUtf8(folder)}}.dump());
}

void MainViewModel::publishAll() {
    publishPlaces();
    publishFolder();
    chordsSent_.clear();
    publishState();
    publishTransport();
}

void MainViewModel::publishState() {
    json state = {{"type", "state"}, {"project", nullptr}};
    if (project_) {
        const auto loaded = [this](int id) {
            const auto found = effects_.find(id);
            return found != effects_.end() && found->second.ok;
        };
        json tracks = json::array();
        for (const Track& track : project_->tracks()) {
            json notes = json::array();
            if (!track.audio && !track.automation) for (const Note& note : track.notes) notes.push_back({note.pitch, note.start, note.length, note.chord, note.velocity, note.technique});
            json frets = json::array();
            if (track.guitar) for (const GuitarChord& c : guitarChords(*project_, track)) frets.push_back({c.start, c.end, c.pick, c.shapes});
            const ChannelStrip& s = track.strip;
            json pads = json::object();
            for (const auto& [pitch, sample] : track.pads) pads[std::to_string(pitch)] = {sample->id, sample->name};
            json names = json::object();
            for (const auto& [pitch, name] : track.padNames) names[std::to_string(pitch)] = name;
            json mixes = json::object();
            for (const auto& [pitch, mix] : track.padMix) mixes[std::to_string(pitch)] = {mix.volume, mix.pan};
            json shapes = json::object();
            for (const auto& [pitch, knobs] : track.padKnobs) shapes[std::to_string(pitch)] = knobs;
            json ring = json::object();  // シンバルが鳴り続ける秒数(画面の余韻の帯)
            for (const int pitch : {46, 49, 51, 52, 55}) {
                if (!track.drum) break;
                const auto loaded = track.pads.find(pitch);
                const SamplePtr sample = loaded != track.pads.end() ? loaded->second : drums::builtin(pitch);
                if (sample) ring[std::to_string(pitch)] = drums::seconds(*sample);
            }
            json clips = json::array();
            if (track.audio) for (const Clip& clip : track.clips) clips.push_back({clip.start, clipBeats(clip, project_->bpm), clip.sample->id});
            json plugin = nullptr;
            if (track.plugin) {
                const auto loaded = loaded_.find(track.id);
                plugin = {{"path", track.plugin->path}, {"classId", track.plugin->classId}, {"name", track.plugin->name},
                          {"missing", loaded == loaded_.end() || !loaded->second.ok}};
            }
            json points = json::array();
            for (const AutoPoint& point : track.points) points.push_back({point.beat, point.value});
            json amounts = json::object();
            for (const auto& [id, amount] : track.sends) amounts[std::to_string(id)] = amount;
            tracks.push_back({{"audio", track.audio}, {"clips", clips}, {"plugin", plugin}, {"drum", track.drum}, {"bass808", track.bass808}, {"knobs808", track.knobs808}, {"guitar", track.guitar}, {"knobsGuitar", track.knobsGuitar}, {"frets", frets}, {"rows", track.rows}, {"padNames", names}, {"padKnobs", shapes}, {"padMix", mixes}, {"resonator", track.resonator}, {"swing", track.swing}, {"pads", pads}, {"ring", ring}, {"id", track.id}, {"name", track.name}, {"number", track.number}, {"notes", notes}, {"volume", s.volume},
                              {"pan", s.pan}, {"mute", s.mute}, {"solo", s.solo}, {"column", s.column}, {"row", s.row}, {"inserts", effects(track.inserts, loaded)}, {"sends", amounts},
                              {"automation", track.automation}, {"points", points}, {"output", track.output}});
        }
        json buses = json::array();
        for (const SendBus& s : project_->sends) buses.push_back({{"id", s.id}, {"level", s.level}, {"inserts", effects(s.inserts, loaded)}});
        json transposes = json::array();
        for (const Transpose& t : project_->transposes()) transposes.push_back({t.beat, t.semitones});
        state["project"] = {{"name", project_->name},
                            {"transpose", transposes},
                            {"bpm", project_->bpm},
                            {"master", project_->master},
                            {"inserts", effects(project_->inserts, loaded)},
                            {"sends", buses},
                            {"path", toUtf8(store_.currentFile())},
                            {"tracks", tracks},
                            {"dirty", dirty_},
                            {"saveFailed", saveFailed_}};
        if (const auto peek = store_.peek()) state["project"]["peek"] = *peek;
    }
    view_.send(state.dump());
    publishAudioChords();
}

void MainViewModel::publishFolder() {
    const FolderListing listing = listFolder(folder_);
    json folders = json::array(), projects = json::array(), cakewalk = json::array();
    for (const fs::path& path : listing.folders) folders.push_back(entry(path));
    for (const fs::path& path : listing.projects) projects.push_back(entry(path));
    for (const fs::path& path : listing.cakewalk) cakewalk.push_back(entry(path));
    view_.send(json{{"type", "folder"},
                    {"path", toUtf8(folder_)},
                    {"parts", breadcrumbs(folder_)},
                    {"folders", folders},
                    {"projects", projects},
                    {"cakewalk", cakewalk}}
                   .dump(-1, ' ', false, json::error_handler_t::replace));
}

// 検索の元になる、今のフォルダとその下の曲の一覧
void MainViewModel::searchProjects() {
    json projects = json::array();
    for (const fs::path& path : findProjects(folder_)) {
        json item = entry(path);
        const fs::path parent = path.parent_path();
        item["folder"] = parent == folder_ ? std::string() : toUtf8(parent.lexically_relative(folder_));
        projects.push_back(std::move(item));
    }
    view_.send(json{{"type", "projectIndex"}, {"path", toUtf8(folder_)}, {"projects", projects}}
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
    if (cakewalk::isProjectFile(file)) return publishCakewalkInfo(file);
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
