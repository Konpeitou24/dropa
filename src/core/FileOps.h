#pragma once
#include <filesystem>

namespace dropa {

// 曲選びの画面の操作。扱うのは .dropa ファイルだけ
bool isProjectFile(const std::filesystem::path& file);

// file を folder へ写す(move なら移す)。同じ名前があれば「名前_1」にする。上書きはしない
bool transferProject(const std::filesystem::path& file, const std::filesystem::path& folder, bool move);

// source のフォルダーを into の中へ写す。同じ名前があれば「名前_1」にする。できた場所を返す
// フォルダーでない時、into が source の中の時、写し切れない時は空(作りかけは残さない)
std::filesystem::path copyFolder(const std::filesystem::path& source, const std::filesystem::path& into);

// ごみ箱へ移す仕組み(OS ごと)
class IFileTrash {
public:
    virtual ~IFileTrash() = default;
    virtual bool recycle(const std::filesystem::path& file) = 0;
};

// ファイルのある場所をエクスプローラーで開いて、選んで見せる(OS ごと)。ファイルは実行しない
class IFileReveal {
public:
    virtual ~IFileReveal() = default;
    virtual bool reveal(const std::filesystem::path& file) = 0;
};

}  // namespace dropa
