#pragma once
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "AudioWriter.h"
#include "Player.h"
#include "Project.h"

namespace dropa {

struct ExportOptions {
    std::string format = "wav24";
    double quality = 0.6;               // ogg だけ
    bool split = false;                 // トラックごとに別のファイル
    std::string container = "folder";   // split の時: "none" "folder" "zip"
    std::string pattern = "{song}_{track}";  // {song} {track} {no}
    bool center = false;                // 左右の振りを、すべて中央に
    bool dry = false;                   // エフェクトをすべて外す
    bool songFolder = true;             // 曲名のフォルダを作る
    std::filesystem::path folder;       // 書き出し先
    std::string song;                   // UTF-8
    std::map<int, std::string> names;   // トラックの表示名
    int rate = 48000;
};

struct ExportFile {
    int track;         // 0 なら全部を混ぜた1本
    std::string name;  // 拡張子なし。ファイル名に使える形にしてある
};

// ファイル名に使えない文字を置き換える
std::string fileName(const std::string& text);
// 何を書き出すか。鳴らないトラック(ミュート、ソロの外、中身なし)は入れない
std::vector<ExportFile> planExport(const Project& project, const ExportOptions& options);

// 曲を実時間より速く作ってファイルにする。step を呼ぶたびに少しずつ進むので、画面は固まらない。
// 再生と同じ Player で作るので、聞いている音と同じになる
class ExportJob {
public:
    ExportJob(const Project& project, ExportOptions options, Instruments instruments, WriterFactory writers,
              EffectPlugins effects = {});
    ~ExportJob() { cancel(); }

    void step(std::chrono::milliseconds budget);
    void cancel();  // 作りかけのファイルは消す
    bool done() const { return done_; }
    const std::string& error() const { return error_; }  // "empty" か "write"。無ければ空
    double progress() const;
    const std::filesystem::path& result() const { return result_; }  // 出来たファイルかフォルダ

private:
    bool open();   // 次のファイルを始める
    void finish();
    void fail(const char* reason);

    Project project_;
    ExportOptions options_;
    Instruments instruments_;
    EffectPlugins effects_;
    WriterFactory writers_;
    std::vector<ExportFile> files_;
    std::size_t index_ = 0;
    long long frames_ = 0, length_ = 0;
    std::unique_ptr<Player> player_;
    std::unique_ptr<IAudioWriter> writer_;
    std::filesystem::path directory_, zip_, result_;
    std::vector<std::filesystem::path> made_;  // やめた時に消すもの(作った順)
    std::string error_;
    bool done_ = false;
};

}  // namespace dropa
