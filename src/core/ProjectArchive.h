#pragma once
#include <filesystem>
#include <optional>
#include <string>

// .dropa(zip) と作業フォルダの変換。中身の意味は知らないので、
// 将来サンプルなどのファイルが増えても変更しなくてよい。
namespace dropa::archive {

// folder 内の全ファイルを zip にまとめる。一時ファイルに書いてから置き換える。
bool pack(const std::filesystem::path& folder, const std::filesystem::path& file);

// zip を folder に展開する。folder の外へ出る名前が含まれていたら失敗する。
bool unpack(const std::filesystem::path& file, const std::filesystem::path& folder);

// 展開せずに、zip の中の1ファイルだけを読む
std::optional<std::string> readText(const std::filesystem::path& file, const char* name);

}  // namespace dropa::archive
