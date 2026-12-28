#pragma once
#include <filesystem>

namespace dropa {

// 曲選びの画面の操作。扱うのは .dropa ファイルだけ
bool isProjectFile(const std::filesystem::path& file);

// file を folder へ写す(move なら移す)。同じ名前があれば「名前 (2)」にする。上書きはしない
bool transferProject(const std::filesystem::path& file, const std::filesystem::path& folder, bool move);

// ごみ箱へ移す仕組み(OS ごと)
class IFileTrash {
public:
    virtual ~IFileTrash() = default;
    virtual bool recycle(const std::filesystem::path& file) = 0;
};

}  // namespace dropa
