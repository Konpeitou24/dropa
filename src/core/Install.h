#pragma once
#include <filesystem>
#include <string>

namespace dropa::install {

// staged(展開した新しい版)を folder(いまの導入先)へ入れる。
// 実行中の exe も名前は変えられるので、古い物は「名前.old」に退けてから置く。途中で失敗したら元に戻す。
bool swapIn(const std::filesystem::path& staged, const std::filesystem::path& folder, const std::string& exeName);

// 前の版の残りを消す。消すのは Dropa が配る名前の物だけ(同じ場所の利用者の「.old」には触れない)
void removeOld(const std::filesystem::path& folder, const std::string& exeName);

}  // namespace dropa::install
