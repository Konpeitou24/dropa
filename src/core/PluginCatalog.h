#pragma once
#include <filesystem>
#include <vector>

namespace dropa {

// 見つかった VST3。中身は読み込まず、名前と場所だけを扱う
struct PluginFile {
    std::filesystem::path path;    // .vst3 のファイルかフォルダ
    std::filesystem::path folder;  // 見つけた時に探していたフォルダ
};

struct PluginScan {
    std::vector<PluginFile> plugins;             // 名前順。同じ場所は1回だけ
    std::vector<std::filesystem::path> missing;  // 開けなかったフォルダ
};

PluginScan scanPlugins(const std::vector<std::filesystem::path>& folders);

// 曲に残した場所から、読み込むファイルを決める。bundled は同梱のエフェクトのフォルダ
std::filesystem::path locatePlugin(const std::filesystem::path& saved, const std::filesystem::path& bundled);

}  // namespace dropa
