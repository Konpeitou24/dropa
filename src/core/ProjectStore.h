#pragma once
#include <nlohmann/json.hpp>
#include <set>
#include <string>

#include "IProjectStore.h"

namespace dropa {

// .dropa を作業フォルダに展開して編集し、保存のたびにまとめ直す。
class ProjectStore : public IProjectStore {
public:
    explicit ProjectStore(std::filesystem::path workRoot) : workRoot_(std::move(workRoot)) { removeStale(); }
    bool lostSound() const override { return !lost_.empty(); }

    std::optional<Project> create(const std::filesystem::path& file, const Project& project) override;
    std::optional<Project> open(const std::filesystem::path& file) override;
    bool save(const Project& project) override;
    std::optional<ProjectInfo> inspect(const std::filesystem::path& file) const override;
    void close() override;
    std::filesystem::path currentFile() const override { return file_; }
    std::optional<std::vector<int>> peek() const override;
    void setPeek(const std::vector<int>& tracks) override { document_["view"]["peek"] = tracks; }

private:
    std::filesystem::path newWorkFolder() const;
    void removeStale() const;

    std::filesystem::path workRoot_;
    std::filesystem::path workFolder_;
    std::filesystem::path file_;
    nlohmann::json document_;  // 知らない項目も捨てずに保存し直すために保持する
    std::set<std::string> lost_;  // 読めなかった音。ファイルと項目を残す
};

}  // namespace dropa
