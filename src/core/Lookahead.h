#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Instrument.h"
#include "Schedule.h"

namespace dropa {

class DiskCache;

// 差し込み音源のトラックを先読みする相手。再生に使う物とは別に読み込んだ、同じ設定の音源
struct Reader {
    std::shared_ptr<IInstrument> instrument;
    std::uint64_t stamp = 0;  // 音源の設定とテンポから決まる値。違えば作り直す
    long long readyAt = 0;    // 音色の読み込みを待つ期限(steady_clock のミリ秒)。それまでは作り始めない
    std::string plugin;       // どの音源か。同じ音源は、同時には作らない
};
using Readers = std::map<int, Reader>;  // トラックごと

// 1トラック分の先読みした音(音量と左右を掛ける前)。小節ごとに持ち、出来た小節から使える。
// 出来た小節は書き換えないので、音声スレッドは待たずに読める
class CachedTrack {
public:
    using Bar = std::shared_ptr<const std::vector<float>>;  // 左右交互。無音の小節は空(持たない)

    using Peaks = std::shared_ptr<const std::vector<std::uint8_t>>;  // 波形の表示用。区間ごとの最大の大きさ
    static constexpr int kPeaksPerBar = 64;

    CachedTrack(int track, double bpm, double rate, std::vector<PlayNote> notes, Reader reader = {});
    const Reader& reader() const { return reader_; }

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
    Bar bar(int bar) const { return data_[bar]; }  // has の時に呼ぶ
    double millisPerBar() const;                // 1小節を作るのにかかる時間の目安。まだ分からなければ 0
    int readyCount(int from, int count) const;  // from から count 小節のうち、出来ている数
    bool complete() const { return left_.load(std::memory_order_acquire) == 0; }
    bool sounded() const { return sounded_.load(); }  // 音のある小節が出来たことがあるか
    int buildMillis() const { return static_cast<int>(micros_.load() / 1000); }  // 作るのにかかった時間

    // frame の音を足す。has(barOf(frame)) の時に呼ぶ
    void add(long long frame, float& left, float& right) const noexcept;

    // 以下は Lookahead が使う
    void reuse(const CachedTrack& old, int barsKept);  // 作り始める前に、変わらない小節を引き継ぐ
    void put(int bar, Bar data);
    void spent(long long micros) {
        micros_ += micros;
        ++timed_;
    }
    bool saved() const { return saved_.load(); }  // ディスクに残したか(残さないと決めた分も含む)
    void markSaved() { saved_ = true; }
    const std::string& key() const { return key_; }  // ディスクでの名前。作る側のスレッドだけが使う
    void setKey(std::string key) { key_ = std::move(key); }

private:
    int track_;
    double bpm_, rate_, framesPerBar_;
    std::vector<PlayNote> notes_;
    Reader reader_;
    std::vector<Bar> data_;
    std::vector<Peaks> peaks_;
    std::unique_ptr<std::atomic<bool>[]> ready_;
    std::atomic<int> left_{0};
    std::atomic<bool> sounded_{false};
    std::atomic<long long> micros_{0};
    std::atomic<int> timed_{0};  // micros_ に入っている小節の数
    std::atomic<bool> saved_{false};
    std::string key_;
};

// 裏のスレッドで、トラックごとの音を先に作る。呼ぶのは画面側のスレッドだけ
class Lookahead {
public:
    using Tracks = std::map<int, std::shared_ptr<CachedTrack>>;

    ~Lookahead() { cancel(); }

    // 残す先。全部作り終えて delayMillis の間なにも頼まれなければ、ディスクへ書き出す。cancel 中に呼ぶ
    void setStore(DiskCache* store, int delayMillis = 3000) {
        store_ = store;
        saveDelay_ = delayMillis;
    }

    // 新しい並びで作り直す。変わっていないトラックと、変わった所より前の小節は引き継ぎ、fromBeat の小節から先に作る
    const Tracks& update(std::map<int, std::vector<PlayNote>> notes, double bpm, double rate, double fromBeat,
                         const Readers& readers = {});
    void resume(double fromBeat);  // 作りかけを、fromBeat の小節から続ける
    void cancel();                 // 作るのをやめる(出来た小節は残る)
    void clear() {                 // 曲を閉じる: やめて、作った分も手放す
        cancel();
        latest_.clear();
    }
    std::string takeError();       // 作るのに失敗した理由。無ければ空
    void wait();                   // 作り終えるまで待つ(テスト用)
    const Tracks& latest() const { return latest_; }

private:
    void start(double fromBeat);
    Tracks latest_;
    std::thread worker_;
    std::atomic<bool> quit_{false};
    void fail(const char* what);
    std::mutex errorMutex_;
    std::string error_;
    std::mutex sleepMutex_;
    std::condition_variable sleep_;  // 書き出し前の待ちを、すぐ打ち切れるように
    DiskCache* store_ = nullptr;
    int saveDelay_ = 3000;
};

}  // namespace dropa
