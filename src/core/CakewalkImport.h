#pragma once
// Cakewalk のプロジェクトを Dropa の曲にする
#include <filesystem>
#include <optional>

#include "Project.h"

namespace dropa::cakewalk {

struct Imported {
    Project project;
    bool lostSound = false;  // 見つからないか読めない録音があった
};

bool isProjectFile(const std::filesystem::path& file);  // 拡張子だけで見る
std::optional<Imported> import(const std::filesystem::path& file);

}  // namespace dropa::cakewalk
