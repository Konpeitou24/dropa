#pragma once
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Effects.h"
#include "Instrument.h"
#include "Lookahead.h"
#include "Metronome.h"
#include "Schedule.h"
#include "TrackRenderer.h"
#include "TruePeak.h"

namespace dropa {

// メーターに出す、前に読んでからの最大の大きさ
struct Levels {
    std::vector<std::array<float, 2>> channels;  // Mix の並び順。{左, 右}
    float left = 0.0f;
    float right = 0.0f;
    std::vector<std::array<float, 2>> channelsTrue;  // ランプ用の True Peak(1.0 を超えたら割れる)
    float leftTrue = 0.0f;
    float rightTrue = 0.0f;
    std::vector<std::pair<int, float>> wave;  // マスターの波形: {拍を kWavePerBeat で割った番号, 最大の大きさ}
};

constexpr int kWavePerBeat = 32;  // 画面側(wave.js)と合わせる

// 画面に出す、先読みできた波形の変わった分
struct TrackWave {
    int track;
    int bars;                                             // このトラックの小節の数(これより後ろは無音)
    std::vector<std::pair<int, CachedTrack::Peaks>> set;  // {小節, 大きさ}。空なら消す
};

// トラックに差し込む音源。無いトラックは仮音源で鳴る
using Instruments = std::map<int, std::shared_ptr<IInstrument>>;
using EffectPlugins = std::map<int, std::shared_ptr<EffectUnit>>;  // {差したエフェクトの ID, 読み込んだ VST3}

// 再生中の音を作る。トラックごとの音(TrackRenderer)に音量と左右を掛けて混ぜ、メトロノームを足す。OS に依存しないのでそのままテストできる。
class Player {
public:
    Metronome& metronome() { return metronome_; }
    const Metronome& metronome() const { return metronome_; }

    void start(double sampleRate, double from = 0.0);
    // 曲を閉じた時に、トラックと音と先読みを手放す。音声のスレッドが render を呼んでいない時だけ呼ぶ
    void unload();
    // 次の start の後、曲を進めずにクリックだけを beats 拍鳴らしてから始める
    void countIn(int beats) { countNext_ = beats; }
    double countRemaining() const { return countLeft_.load(); }  // 残りの拍。数えていなければ 0
    void setBpm(double bpm);        // 画面側のスレッドから
    // from〜to 拍を繰り返す。to が from 以下なら繰り返さない。画面側のスレッドから、再生中でもよい
    void setLoop(double from, double to) {
        loopTo_ = 0.0;
        loopFrom_ = from;
        loopTo_ = to;
    }
    void enableLookahead() { lookaheadOn_ = true; }  // 音を先に作って鳴らす。次の setNotes から効く
    // 作った音をディスクにも残す。鳴らす前に呼ぶ
    void setDiskCache(DiskCache* store, int delayMillis = 3000) { lookahead_.setStore(store, delayMillis); }
    void setWaitSeconds(double seconds) { waitSeconds_ = seconds; }  // 再生中に待てる長さ
    bool timedOut() const { return timedOut_.load(); }  // 待ちきれない。画面側が再生を止める
    // 再生中に音の準備で止まった記録。無ければ空
    std::string stallReport() const;
    int startTrack() const { return startTrack_.load(); }  // 鳴り始めに待ったトラック。待っていなければ -1
    void cancelLookahead() { lookahead_.cancel(); }  // 先読みの手を止める(次の setNotes で続く)
    // 差し込み音源のトラックを先読みする相手。次の setNotes から効く
    void setReaders(Readers readers) { readers_ = std::move(readers); }
    void waitLookahead() { lookahead_.wait(); }  // テスト用
    int loading() const { return loading_.load(); }  // 先読み待ちなら 0〜99、待っていなければ -1
    std::vector<TrackWave> takeWaves();              // 前に呼んでから変わった波形(画面側のスレッドから)
    void resetWaves() { sent_.clear(); }             // 次の takeWaves で全部渡し直す
    bool wavesPending() const { return pending_; }   // まだ作っている途中の波形がある
    int lookaheadMillis() const;                      // 作るのにかかった時間(画面側のスレッドから)
    void setNotes(std::vector<PlayNote> notes);  // 画面側のスレッドから。再生中でも差し替えられる
    void setMix(Mix mix);                        // 同上
    void setInstruments(const Instruments& instruments);  // 同上
    void setEffectPlugins(const EffectPlugins& plugins);  // 同上
    // 差し込み音源のトラック。音源を貸していない間(停止中)でも、内蔵の音で先読みしないように教える
    void setExternalTracks(std::set<int> tracks) { externalTracks_ = std::move(tracks); }
    Levels takeLevels();                          // 画面側のスレッドから
    std::string takeError() { return lookahead_.takeError(); }  // 先読みの失敗
    void dropAuditions();  // まだ鳴らしていない試し聞きを捨てる。音声スレッドが止まっている間に呼ぶ
    void releaseInstruments();  // 差し込み音源の鍵を離す。音声スレッドが止まっている間に呼ぶ
    void audition(const PlayNote& note, double seconds);  // 試し聞き。曲の位置と関係なく、すぐに鳴らす
    void render(float* interleaved, int frames, int channels);

private:
    static constexpr int kFade = 256;  // 作り直した音に替える時の、つなぎの長さ

    // トラックの音量と左右
    struct Strip {
        float left = 1.0f, right = 1.0f;      // いまの音量
        float toLeft = 1.0f, toRight = 1.0f;  // 目標(急に変えるとノイズになるので、少しずつ近づける)
        int channel = -1;
        const std::vector<AutoPoint>* points = nullptr;  // mix_ の中を指す。aim で毎回取り直す
        float automation = -1.0f;                        // いまの倍率。負はすぐ合わせる
        std::array<float, kMaxSends> send{}, toSend{};  // 送る量
    };
    // かける順に並べたエフェクト。鳴らし終わるまで持っておく
    using Rack = std::vector<std::shared_ptr<EffectUnit>>;
    // 画面側で作って持ち続ける。音声スレッドは、待ちの中身を入れ替えるだけ
    struct Lane {
        explicit Lane(int id) : renderer(id) {}
        TrackRenderer renderer;
        Strip strip;
        std::vector<PlayNote> notes;  // 差し替え待ち。入れ替えた後の古い中身は、次の差し替えで解放する
        std::shared_ptr<IInstrument> instrument;  // 同上
        Rack rack, pendingRack;       // インサート。rack は音声スレッドが使う
        bool rackChanged = false;
        bool notesChanged = false, instrumentChanged = false;
        // 先読みした音。pendingCache は mutex_ で守り、残りは音声スレッドが使う
        std::shared_ptr<CachedTrack> pendingCache, next, cache, old;
        int fade = kFade;
    };
    static constexpr std::size_t kMeters = 256;

    Lane& lane(int id);  // mutex_ を取ってから。無ければ作る
    Rack rack(const std::vector<Effect>& effects) const;
    void setRacks(const Mix& mix);
    void runRack(const Rack& units, float* left, float* right, int frames) noexcept;
    void takePending();
    void aim(Lane& track) const;
    void mixTrack(Lane& track, const double* positions, int frames, float* left, float* right);
    void record(double position, float peak);
    void publishCaches();                                   // mutex_ を取ってから
    void refresh(std::map<int, std::vector<PlayNote>> notes, double bpm);  // 先読みを作り直して渡す
    bool cacheReady();                                      // 音声スレッド。false なら、位置を進めずに待つ
    void waited(int frames);                                // 同上。待った長さを数える
    void waitedAtStart(int frames, double limit);           // 同上。鳴り始める前の分
    void meterChannels(int frames);

    Metronome metronome_;
    Metronome count_;  // 録音の前の数え。曲の位置は進めない
    int countNext_ = 0;  // 画面側
    std::atomic<double> countLeft_{0.0};

    // 先読み。cache の持ち主は kept_ で、音声スレッドは解放しない
    static constexpr int kLeadBars = 2;                    // 鳴らし始める前にそろえる小節
    static constexpr double kCacheBytes = 1024.0 * 1024.0 * 1024.0;  // メモリに持つ上限。超える分はその場で作る
    bool lookaheadOn_ = false;
    Lookahead lookahead_;
    std::vector<std::shared_ptr<CachedTrack>> kept_;       // 画面側が使う
    Readers readers_;                                      // 画面側のスレッドだけが使う
    std::set<int> externalTracks_;                         // 画面側のスレッドだけが使う
    std::set<int> instrumentTracks_;                       // 同上。差し込み音源は先読みしない
    std::map<int, std::vector<std::pair<bool, CachedTrack::Peaks>>> sent_;  // 同上。画面へ渡した波形
    bool pending_ = false;                                 // 同上
    bool holding_ = false;                                 // 音声スレッドが使う
    bool fresh_ = true;                                    // 同上。鳴らし始める前(音量はすぐに合わせてよい)
    std::atomic<int> loading_{-1};
    std::atomic<double> waitSeconds_{3.0};
    std::atomic<bool> timedOut_{false};
    bool started_ = false;               // 音声スレッドが使う。一度でも鳴ったか
    long long stalled_ = 0;              // 同上。いま待っているサンプル数
    static constexpr double kStartLimit = 30.0;  // 秒。鳴り始める前に、進まないまま待つ上限
    long long startWaited_ = 0;  // 音声スレッド。鳴り始める前に、進まないまま待ったサンプル数
    int startLacking_ = -1;      // 同上。その時に足りなかった小節の数
    const CachedTrack* lacking_ = nullptr;  // 同上。いちばん時間のかかる、まだのトラック
    int lackingBars_ = 0;
    std::atomic<int> stalls_{0}, stallBar_{0}, stallTrack_{0}, startTrack_{-1};
    std::atomic<long long> longestStall_{0};

    double sampleRate_ = 48000.0;
    std::atomic<double> loopFrom_{0.0}, loopTo_{0.0};
    double fadeAt_ = 0.0;  // 音声スレッド。先読みした音を、この拍の手前で絞る(0 は絞らない)

    std::mutex mutex_;
    std::map<int, std::unique_ptr<Lane>> registry_;  // 持ち主。音声スレッドが動いている間は消さない
    std::vector<Lane*> tracks_;                      // 音声スレッドが使う
    std::vector<Lane*> pendingTracks_;               // 差し替え待ち
    bool tracksChanged_ = false;
    std::set<SamplePtr> retained_;  // 鳴っているかもしれない音を、音声スレッドで解放しないように持っておく
    bool changed_ = false;
    static constexpr std::size_t kAuditions = 32;
    struct Audition {
        Lane* track;
        PlayNote note;
        double seconds;
    };
    std::vector<Audition> pendingAuditions_, auditions_;
    Mix pendingMix_;
    bool mixChanged_ = false;
    Mix mix_;  // 音声スレッドが使う
    EffectPlugins plugins_;  // 画面側が使う
    Mix rackMix_;            // 同上。VST3 が読み込み直されたら、並べ直す
    Rack masterRack_, pendingMasterRack_;
    struct Return {
        Rack rack;
        float level = 0.0f;
    };
    std::array<Return, kMaxSends> returns_, pendingReturns_;
    std::array<std::array<float, kBlock>, kMaxSends * 2> sendBuffer_{};  // 送り先 * 2 + 左右
    void runSends(float* left, float* right, int frames) noexcept;
    bool masterRackChanged_ = false;
    std::size_t channelCount_ = 0;  // 画面側が使う(メーターの数)
    float master_ = 1.0f;

    std::array<std::atomic<float>, kMeters * 2> peaks_{};  // [トラック * 2 + 左右]
    std::array<std::atomic<float>, 2> output_{};
    std::array<std::atomic<float>, kMeters * 2> truePeaks_{};
    std::array<std::atomic<float>, 2> outputTrue_{};

    // メーターは、同じトラックの音を全部足してから測る。[トラック][左右][まとまりの中の位置]
    std::vector<float> bus_ = std::vector<float>(kMeters * 2 * kBlock, 0.0f);
    std::array<TruePeak, kMeters * 2> channelTrue_{};
    std::array<TruePeak, 2> masterTrue_{};

    // 波形の受け渡し。書くのは音声スレッド、読むのは画面側だけなので、待たずに済むリングにする
    static constexpr std::size_t kWaveRing = 1024;
    std::array<std::pair<int, float>, kWaveRing> wave_{};
    std::atomic<std::size_t> waveWritten_{0}, waveRead_{0};
    int waveBin_ = -1;
    float wavePeak_ = 0.0f;
};

}  // namespace dropa
