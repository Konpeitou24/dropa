#pragma once
// Cakewalk のプロジェクト(.cwp)を読む。非公開の形式を調べて読むので、分かった所だけを取り出す
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace dropa::cakewalk {

constexpr int kTicksPerBeat = 960;

// 位置と長さは曲の先頭からの tick
struct MidiNote {
    long long start;
    long long length;
    int pitch;
    int velocity;
};

struct AudioClip {
    long long start;
    double offset;  // 元の音の何秒目から
    double length;  // 秒
    std::string name;  // Audio フォルダの中の wav の名前(拡張子なし)
};

struct Track {
    std::string name;
    std::vector<MidiNote> notes;  // 始まる順
    std::vector<MidiNote> hidden;  // クリップを削って鳴らなくなった音。聞こえる音と同じ物は入れない
    std::vector<AudioClip> clips;
};

struct Song {
    double bpm = 120.0;
    std::vector<Track> tracks;  // 中身のあるトラックだけ
};

// 壊れたファイルや別の形式は nullopt
std::optional<Song> parse(const unsigned char* data, std::size_t size);
std::optional<Song> read(const std::filesystem::path& file);

}  // namespace dropa::cakewalk
