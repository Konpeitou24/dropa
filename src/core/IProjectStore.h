#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "Project.h"

namespace dropa {

// プロジェクトの作成・読み込み・保存の窓口
class IProjectStore {
public:
    virtual ~IProjectStore() = default;
    // 失敗したら std::nullopt / false。同名ファイルがあるときは上書きしない。
    virtual std::optional<Project> create(const std::filesystem::path& file, const Project& project) = 0;
    virtual std::optional<Project> open(const std::filesystem::path& file) = 0;
    virtual bool save(const Project& project) = 0;
    virtual void close() = 0;  // 作業フォルダを片付ける
    virtual std::filesystem::path currentFile() const = 0;
};

}  // namespace dropa
