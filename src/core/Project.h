#pragma once
#include <string>
#include <vector>

namespace dropa {

// MIDI のノート。start と length は拍。start は曲の先頭から数える
struct Note {
    int pitch;  // MIDI ノート番号(60 = C4)
    double start;
    double length;
    int chord = 0;  // 和音の予想: 0=自動 / 1=外す / 2=入れる
};

constexpr double kMaxGain = 2.0;  // 約 +6dB

// ミキサーの1列分。column と row は画面に置いたマス(-1 はまだ置いていない = 自動で並べる)
struct ChannelStrip {
    double volume = 1.0;  // 倍率
    double pan = 0.0;     // -1(左) 〜 1(右)
    bool mute = false;
    bool solo = false;
    int column = -1;
    int row = -1;
};

struct Track {
    int id;
    std::string name;  // UTF-8。空なら画面側が既定の名前を出す
    std::vector<Note> notes{};
    ChannelStrip strip{};
};

constexpr double kMinBpm = 20.0;
constexpr double kMaxBpm = 999.0;

// Model: 曲の中身だけを持ち、画面やファイルを知らない。
class Project {
public:
    std::string name;
    double bpm = 120.0;
    double master = 1.0;  // 全体の音量(倍率)

    void setBpm(double value);
    const Track& addInstrumentTrack();
    bool removeTrack(int id);
    bool renameTrack(int id, std::string name);  // 変わらなければ false。空は既定の名前に戻す

    // from 以上 to 未満で始まるノートを入れ替える(フォーカスした範囲の編集)。範囲外の指定は捨てる
    bool setNotes(int trackId, double from, double to, const std::vector<Note>& notes);
    bool setChannel(int id, double volume, double pan, bool mute, bool solo);  // 範囲外は丸める
    bool placeStrip(int id, int column, int row);
    void setMaster(double volume);
    const std::vector<Track>& tracks() const { return tracks_; }

    // 読み込み用: 保存されていたトラックをIDごと復元する
    void restoreTrack(Track track);

private:
    Track* findTrack(int id);

    std::vector<Track> tracks_;
    int nextId_ = 1;  // 削除してもIDは使い回さない
};

}  // namespace dropa
