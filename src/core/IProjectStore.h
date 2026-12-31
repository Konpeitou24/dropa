#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>
#include <string>

#include "Project.h"

namespace dropa {

// 開かずに一覧で見せるための情報。時刻は 1970年からの秒数(0 は記録なし)
struct ProjectInfo {
    std::string name;
    double bpm = 0.0;
    int tracks = 0;
    std::int64_t createdAt = 0;
    std::int64_t modifiedAt = 0;
    std::uintmax_t size = 0;
};

// プロジェクトの作成・読み込み・保存の窓口
class IProjectStore {
public:
    virtual ~IProjectStore() = default;
    // 失敗したら std::nullopt / false。同名ファイルがあるときは上書きしない。
    virtual std::optional<Project> create(const std::filesystem::path& file, const Project& project) = 0;
    virtual std::optional<Project> open(const std::filesystem::path& file) = 0;
    virtual bool save(const Project& project) = 0;
    virtual std::optional<ProjectInfo> inspect(const std::filesystem::path& file) const = 0;
    virtual void close() = 0;
    virtual bool lostSound() const { return false; }  // 開いた曲に読めない音があった  // 作業フォルダを片付ける
    virtual std::filesystem::path currentFile() const = 0;
    // 曲と一緒に持つ画面の設定: 後ろに重ねるトラック。まだ選んでいなければ nullopt。次の save で残る
    virtual std::optional<std::vector<int>> peek() const { return std::nullopt; }
    virtual void setPeek(const std::vector<int>&) {}
};

}  // namespace dropa
