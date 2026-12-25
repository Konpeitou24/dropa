#pragma once
#include <string>
#include <vector>

namespace dropa {

struct Track {
    int id;
    std::string name;  // UTF-8。空なら画面側が既定の名前を出す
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
    const std::vector<Track>& tracks() const { return tracks_; }

    // 読み込み用: 保存されていたトラックをIDごと復元する
    void restoreTrack(Track track);

private:
    std::vector<Track> tracks_;
    int nextId_ = 1;  // 削除してもIDは使い回さない
};

}  // namespace dropa
