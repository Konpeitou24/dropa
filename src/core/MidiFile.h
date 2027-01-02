#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Project.h"

// 標準 MIDI ファイル(SMF)の読み書き。位置と長さは拍。
namespace dropa::midi {

struct Part {
    std::string name;  // UTF-8
    bool drum = false;  // 10 番のチャンネルで書く
    std::vector<Note> notes;
};

// 形式1。最初の列はテンポだけ。音の無い列も並びを保つために残す
std::string write(double bpm, const std::vector<Part>& parts);
bool save(const std::filesystem::path& file, double bpm, const std::vector<Part>& parts);
// 読めない中身や、音が1つも無い時は空。テンポだけの最初の列は入れない
std::optional<std::vector<Part>> parse(const std::string& data);
std::optional<std::vector<Part>> load(const std::filesystem::path& file);

}  // namespace dropa::midi
