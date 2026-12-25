#pragma once
#include <string>
#include <vector>

namespace dropa {

// MIDI のノート。start と length は拍。start はクリップの先頭から数える
struct Note {
    int pitch;  // MIDI ノート番号(60 = C4)
    double start;
    double length;
};

// トラック上の MIDI の枠。start と length は拍
struct Clip {
    int id;
    double start;
    double length;
    std::vector<Note> notes;
};

struct Track {
    int id;
    std::string name;  // UTF-8。空なら画面側が既定の名前を出す
    std::vector<Clip> clips{};
};

constexpr double kMinBpm = 20.0;
constexpr double kMaxBpm = 999.0;

// Model: 曲の中身だけを持ち、画面やファイルを知らない。
class Project {
public:
    std::string name;
    double bpm = 120.0;

    void setBpm(double value);
    const Track& addInstrumentTrack();
    bool removeTrack(int id);
    bool renameTrack(int id, std::string name);  // 変わらなければ false。空は既定の名前に戻す

    // クリップ操作。存在しない指定や、他のクリップと重なる場合は false
    bool addClip(int trackId, double start, double length);
    bool moveClip(int trackId, int clipId, double start, double length);
    bool removeClip(int trackId, int clipId);
    bool setNotes(int trackId, int clipId, std::vector<Note> notes);
    const std::vector<Track>& tracks() const { return tracks_; }

    // 読み込み用: 保存されていたトラックをIDごと復元する
    void restoreTrack(Track track);

private:
    Track* findTrack(int id);
    Clip* findClip(int trackId, int clipId);

    std::vector<Track> tracks_;
    int nextId_ = 1;  // 削除してもIDは使い回さない
    int nextClipId_ = 1;
};

}  // namespace dropa
