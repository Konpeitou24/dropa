#include "MainViewModel.h"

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

void MainViewModel::handle(const std::string& message) {
    const json request = json::parse(message, nullptr, false);
    if (!request.is_object()) return;
    try {
        const std::string type = request.value("type", "");
        if (type == "ready") {
            publishPlaces();
            publishFolder();
            publishState();
            publishTransport();
        } else if (type == "browse") {
            const fs::path target = fromUtf8(request.at("path").get<std::string>());
            std::error_code error;
            if (!fs::is_directory(target, error)) return publishError("folder");
            folder_ = target;
            publishFolder();
        } else if (type == "setMetronome") {
            metronome_ = request.at("on").get<bool>();
            audio_.setClickEnabled(metronome_);
            publishTransport();
        } else if (type == "newFolder") {
            createFolder(request.at("name").get<std::string>());
        } else if (type == "create") {
            createProject(request);
        } else if (type == "open") {
            openProject(fromUtf8(request.at("path").get<std::string>()));
        } else if (type == "home") {
            if (closeProject()) publishFolder();
            publishState();
        } else if (project_) {
            if (type == "addTrack") {
                project_->addInstrumentTrack();
                changed();
            } else if (type == "removeTrack") {
                if (project_->removeTrack(request.at("id").get<int>())) changed();
            } else if (type == "setBpm") {
                project_->setBpm(request.at("bpm").get<double>());
                audio_.setBpm(project_->bpm);
                changed();
            } else if (type == "save") {
                save();
            } else if (type == "togglePlay") {
                togglePlay();
            }
        }
    } catch (const json::exception&) {
        // 形式の違う命令は無視する
    }
}

void MainViewModel::createProject(const json& message) {
    const std::string name = message.at("name").get<std::string>();
    if (!isValidFileName(name)) return publishError("create");
    if (!closeProject()) return publishState();

    Project project;
    project.name = name;
    project.setBpm(message.value("bpm", 120.0));
    project_ = store_.create(folder_ / fromUtf8(name + ".dropa"), project);
    publishState();
    if (!project_) publishError("create");
}

void MainViewModel::openProject(const fs::path& file) {
    if (!closeProject()) return publishState();
    project_ = store_.open(file);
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

void MainViewModel::changed() {
    dirty_ = true;
    autoSaver_.schedule();
    publishState();
}

bool MainViewModel::save() {
    autoSaver_.cancel();
    if (!project_ || !dirty_) return true;
    saveFailed_ = !store_.save(*project_);
    dirty_ = saveFailed_;
    if (saveFailed_) autoSaver_.schedule();  // 少し後でもう一度試す
    publishState();
    return !saveFailed_;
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
    playing_ = audio_.play();
    sentBeat_ = -1;
    publishTransport();
    if (!playing_) publishError("audio");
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
    if (audio_.beat() != sentBeat_) publishTransport();  // 拍が変わった時だけ送る
}

void MainViewModel::publishTransport() {
    sentBeat_ = playing_ ? audio_.beat() : 0;
    view_.send(json{{"type", "transport"}, {"playing", playing_}, {"metronome", metronome_}, {"beat", sentBeat_}}.dump());
}

void MainViewModel::discardProject() {
    stopPlayback();
    autoSaver_.cancel();
    project_.reset();
    dirty_ = saveFailed_ = false;
    store_.close();
}

void MainViewModel::publishState() {
    json state = {{"type", "state"}, {"project", nullptr}};
    if (project_) {
        json tracks = json::array();
        for (const Track& track : project_->tracks()) {
            tracks.push_back({{"id", track.id}, {"name", track.name}});
        }
        state["project"] = {{"name", project_->name},
                            {"bpm", project_->bpm},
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

void MainViewModel::publishError(const char* where) {
    view_.send(json{{"type", "error"}, {"where", where}}.dump());
}

}  // namespace dropa
