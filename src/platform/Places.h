#pragma once
#include <filesystem>
#include <vector>

#include "../core/FolderBrowser.h"

namespace dropa::platform {

std::filesystem::path appDataFolder();         // %LOCALAPPDATA%\Dropa
std::filesystem::path defaultProjectFolder();  // ドキュメント\Dropa(なければ作る)
std::vector<Place> standardPlaces();           // よく使う場所とドライブ
std::filesystem::path bundledEffectFolder();  // Dropa に同梱のエフェクト(exe の隣の effects)
std::vector<std::filesystem::path> standardPluginFolders();  // VST3 の標準の置き場所
std::filesystem::path exportFolder();          // ミュージック\\Dropa(作るのは書き出す時)
std::filesystem::path pickFolder(void* ownerWindow);         // フォルダ選択の窓。やめたら空

}  // namespace dropa::platform
