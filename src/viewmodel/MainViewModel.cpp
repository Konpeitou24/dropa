#include "MainViewModel.h"

#include <chrono>

#include "../core/CakewalkImport.h"
#include "../core/PathText.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {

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
    loadAudio();
    if (!project_) publishError("create");
}

void MainViewModel::openProject(const fs::path& file) {
    if (cakewalk::isProjectFile(file)) return importCakewalk(file);
    if (!closeProject()) return publishState();
    project_ = store_.open(file);
    if (project_) history_.reset(*project_);
    syncPlugins();  // 画面に出す前に読み込んでおく
    publishState();
    loadAudio();
    if (!project_) publishError("open");
    else if (store_.lostSound()) publishError("lost");
}

void MainViewModel::createFolder(const std::string& name) {
    std::error_code error;
    if (!isValidFileName(name) || !fs::create_directory(folder_ / fromUtf8(name), error)) {
        return publishError("newFolder");
    }
    folder_ /= fromUtf8(name);
    publishFolder();
}

void MainViewModel::pasteProject(const fs::path& file, bool move) {
    if (!transferProject(file, folder_, move)) publishError("paste");
    publishFolder();
}

// 一覧の曲を、別のフォルダへ引いて落とした
void MainViewModel::moveProject(const fs::path& file, const fs::path& to) {
    const bool moved = transferProject(file, to, true);
    publishFolder();
    if (moved) view_.send(json{{"type", "copied"}, {"paths", json::array({toUtf8(to)})}}.dump(-1, ' ', false, json::error_handler_t::replace));
    else publishError("move");
}

void MainViewModel::trashProject(const fs::path& file) {
    if (!isProjectFile(file) || !trash_ || !trash_->recycle(file)) publishError("delete");
    publishFolder();
}

void MainViewModel::revealProject(const fs::path& file) {
    std::error_code error;
    if (!isProjectFile(file) || !fs::is_regular_file(file, error) || !reveal_ || !reveal_->reveal(file)) publishError("folder");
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

void MainViewModel::tuned(bool moved, bool commit) {
    if (commit) {
        if (moved || live_) changed();
    } else if (moved) {
        live_ = true;
        audio_.setNotes(schedule(*project_));  // 再生中でも、次に鳴る音から変わる
    }
}

void MainViewModel::changed() {
    live_ = false;
    history_.record(*project_);
    apply();
}

void MainViewModel::restore(std::optional<Project> project) {
    if (!project) return;
    finishRecording();
    project_ = std::move(project);
    audio_.setBpm(project_->bpm);
    apply();
}

void MainViewModel::apply() {
    dirty_ = true;
    syncPlugins();
    audio_.setNotes(schedule(*project_));
    audio_.setMix(mixdown(*project_));
    autoSaver_.schedule();
    publishState();
}

bool MainViewModel::save() {
    autoSaver_.cancel();
    capturePlugins();
    if (project_ && refreshReaders()) audio_.setNotes(schedule(*project_));  // 音色を変えた分は作り直す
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
    finishRecording();
    if (!save()) return false;
    discardProject();
    return true;
}

void MainViewModel::discardProject() {
    export_.reset();  // 作りかけのファイルは消える
    stopPlayback();
    startBeat_ = 0.0;
    autoSaver_.cancel();
    project_.reset();
    incoming_ = {};
    history_.reset(Project{});
    dirty_ = saveFailed_ = false;
    syncPlugins();
    remembered_.clear();
    audio_.setMonitoring(false);
    audio_.unload();
    store_.close();
}

void MainViewModel::recover() {
    if (playing_ && !audio_.isPlaying()) stopPlayback();
    publishTransport();
    publishState();
    publishError("unexpected");
}

}  // namespace dropa
