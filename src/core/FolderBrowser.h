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
    std::vector<std::filesystem::path> cakewalk;  // 開くと取り込める Cakewalk の曲(.cwp)
};

FolderListing listFolder(const std::filesystem::path& folder);

// folder とその下にある曲(.dropa と .cwp)。深さと数に上限を付け、広い場所でも固まらないようにする
std::vector<std::filesystem::path> findProjects(const std::filesystem::path& folder);

// 曲のファイルか、名前だけで見る。拡張子の大文字小文字は問わない
bool hasProjectExtension(const std::filesystem::path& file);

// ファイル名に使えない名前を弾く(Windows の規則)
bool isValidFileName(const std::string& name);

}  // namespace dropa
