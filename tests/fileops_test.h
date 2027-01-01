#pragma once
#include <filesystem>
#include <fstream>

#include "../src/core/FileOps.h"

// 曲選びの画面の、ファイルの写しと移動
template <class Check>
void testFileOps(const std::filesystem::path& box, Check check) {
    namespace fs = std::filesystem;
    fs::create_directories(box / "to");
    { std::ofstream(box / "a.dropa") << "x"; }
    check(dropa::transferProject(box / "a.dropa", box, false) && fs::exists(box / "a_1.dropa"), "copy beside itself gets a number");
    check(dropa::transferProject(box / "a.dropa", box, false) && fs::exists(box / "a_2.dropa"), "the next copy takes the next number");
    check(dropa::transferProject(box / "a.dropa", box / "to", true) && !fs::exists(box / "a.dropa") && fs::exists(box / "to" / "a.dropa"), "cut and paste moves");
    check(!dropa::transferProject(box / "none.dropa", box, false), "nothing to paste");
    // フォルダーのコピー(画面へのドラッグ&ドロップ)
    fs::create_directories(box / "song" / "Audio");
    { std::ofstream(box / "song" / "Audio" / "a.wav") << "x"; }
    check(dropa::copyFolder(box / "song", box / "to").filename() == "song" && fs::exists(box / "to" / "song" / "Audio" / "a.wav"),
          "a dropped folder is copied with everything in it");
    check(dropa::copyFolder(box / "song", box / "to").filename() == "song_1", "an existing folder is kept");
    check(dropa::copyFolder(box / "song", box / "song" / "Audio").empty() && dropa::copyFolder(box, box / "to").empty() &&
              dropa::copyFolder(box / "song" / "Audio" / "a.wav", box / "to").empty(),
          "a folder into itself and a plain file are refused");
    fs::remove_all(box);
}
