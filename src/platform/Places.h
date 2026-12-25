#pragma once
#include <filesystem>
#include <vector>

#include "../core/FolderBrowser.h"

namespace dropa::platform {

std::filesystem::path appDataFolder();         // %LOCALAPPDATA%\Dropa
std::filesystem::path defaultProjectFolder();  // ドキュメント\Dropa(なければ作る)
std::vector<Place> standardPlaces();           // よく使う場所とドライブ

}  // namespace dropa::platform
