// ほかの DAW の曲を開く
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

}  // namespace dropa
