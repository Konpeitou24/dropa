#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <thread>
#include <vector>

#include "Schedule.h"

namespace dropa {

// 1トラック分の先読みした音(音量と左右を掛ける前)。小節ごとに持ち、出来た小節から使える。
// 出来た小節は書き換えないので、音声スレッドは待たずに読める
class CachedTrack {
public:
    using Bar = std::shared_ptr<const std::vector<float>>;  // 左右交互。無音の小節は空(持たない)

    using Peaks = std::shared_ptr<const std::vector<std::uint8_t>>;  // 波形の表示用。区間ごとの最大の大きさ
    static constexpr int kPeaksPerBar = 64;

    CachedTrack(int track, double bpm, double rate, std::vector<PlayNote> notes);

    int track() const { return track_; }
    double bpm() const { return bpm_; }
    double rate() const { return rate_; }
    int bars() const { return static_cast<int>(data_.size()); }  // これより後ろは無音
    const std::vector<PlayNote>& notes() const { return notes_; }

    long long frameAt(double beat) const;       // 拍の位置のサンプル番号
    int barOf(long long frame) const;           // そのサンプルがある小節
    long long barStart(int bar) const;          // 小節の最初のサンプル番号
    bool has(int bar) const;                    // 出来ているか(曲より後ろは常に出来ている)
    Peaks peaks(int bar) const;                 // has の時に呼ぶ。無音の小節は空
    int readyCount(int from, int count) const;  // from から count 小節のうち、出来ている数
    bool complete() const { return left_.load(std::memory_order_acquire) == 0; }
    int buildMillis() const { return millis_.load(); }  // 作るのにかかった時間

    // frame の音を足す。has(barOf(frame)) の時に呼ぶ
    void add(long long frame, float& left, float& right) const noexcept;

    // 以下は Lookahead が使う
    void reuse(const CachedTrack& old, int barsKept);  // 作り始める前に、変わらない小節を引き継ぐ
    void put(int bar, Bar data);
    void spent(int millis) { millis_ += millis; }

private:
    int track_;
    double bpm_, rate_, framesPerBar_;
    std::vector<PlayNote> notes_;
    std::vector<Bar> data_;
    std::vector<Peaks> peaks_;
    std::unique_ptr<std::atomic<bool>[]> ready_;
    std::atomic<int> left_{0};
    std::atomic<int> millis_{0};
};

// 裏のスレッドで、トラックごとの音を先に作る。呼ぶのは画面側のスレッドだけ
class Lookahead {
public:
    using Tracks = std::map<int, std::shared_ptr<CachedTrack>>;

    ~Lookahead() { cancel(); }

    // 新しい並びで作り直す。変わっていないトラックと、変わった所より前の小節は引き継ぎ、fromBeat の小節から先に作る
    const Tracks& update(std::map<int, std::vector<PlayNote>> notes, double bpm, double rate, double fromBeat);
    void resume(double fromBeat);  // 作りかけを、fromBeat の小節から続ける
    void cancel();                 // 作るのをやめる(出来た小節は残る)
    void wait();                   // 作り終えるまで待つ(テスト用)
    const Tracks& latest() const { return latest_; }

private:
    void start(double fromBeat);
    Tracks latest_;
    std::thread worker_;
    std::atomic<bool> quit_{false};
};

}  // namespace dropa
