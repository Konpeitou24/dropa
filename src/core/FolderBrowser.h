#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace dropa {

struct Place {
    std::string label;  // ドライブ名など。空なら画面側が kind から文言を引く
    std::string kind;  // 画面でアイコンを選ぶための種類
    std::filesystem::path path;
};

struct FolderListing {
    std::vector<std::filesystem::path> folders;
    std::vector<std::filesystem::path> projects;  // .dropa ファイル
};

FolderListing listFolder(const std::filesystem::path& folder);

// ファイル名に使えない名前を弾く(Windows の規則)
bool isValidFileName(const std::string& name);

}  // namespace dropa
