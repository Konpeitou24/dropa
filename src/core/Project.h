#pragma once
#include <string>
#include <vector>

namespace dropa {

// MIDI のノート。start と length は拍。start は曲の先頭から数える
struct Note {
    int pitch;  // MIDI ノート番号(60 = C4)
    double start;
    double length;
};

struct Track {
    int id;
    std::string name;  // UTF-8。空なら画面側が既定の名前を出す
    std::vector<Note> notes{};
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

    // from 以上 to 未満で始まるノートを入れ替える(フォーカスした範囲の編集)。範囲外の指定は捨てる
    bool setNotes(int trackId, double from, double to, const std::vector<Note>& notes);
    const std::vector<Track>& tracks() const { return tracks_; }

    // 読み込み用: 保存されていたトラックをIDごと復元する
    void restoreTrack(Track track);

private:
    Track* findTrack(int id);

    std::vector<Track> tracks_;
    int nextId_ = 1;  // 削除してもIDは使い回さない
};

}  // namespace dropa
