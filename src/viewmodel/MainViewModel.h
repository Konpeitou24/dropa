#pragma once
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../core/FolderBrowser.h"
#include "../core/IProjectStore.h"
#include "IAutoSaver.h"
#include "IViewChannel.h"

namespace dropa {

// 画面からの命令(JSON)を受けて Model を変更し、結果を画面へ返す。
class MainViewModel {
public:
    MainViewModel(IProjectStore& store, IViewChannel& view, IAutoSaver& autoSaver,
                  std::vector<Place> places, std::filesystem::path startFolder)
        : store_(store), view_(view), autoSaver_(autoSaver),
          places_(std::move(places)), folder_(std::move(startFolder)) {}

    void handle(const std::string& message);
    bool save();          // 未保存の変更があれば保存する
    bool closeProject();  // 保存してから閉じる。保存できなければ閉じない
    void discardProject();

private:
    void createProject(const nlohmann::json& message);
    void openProject(const std::filesystem::path& file);
    void createFolder(const std::string& name);
    void changed();
    void publishState();
    void publishFolder();
    void publishPlaces();
    void publishError(const char* where);

    IProjectStore& store_;
    IViewChannel& view_;
    IAutoSaver& autoSaver_;
    std::vector<Place> places_;
    std::filesystem::path folder_;  // 作成画面で表示中のフォルダ
    std::optional<Project> project_;
    bool dirty_ = false;
    bool saveFailed_ = false;
};

}  // namespace dropa
