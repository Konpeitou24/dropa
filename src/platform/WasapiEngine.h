#pragma once
#include <atomic>
#include <functional>
#include <future>
#include <mutex>
#include <thread>

#include "../audio/IAudioEngine.h"
#include "../core/IErrorLog.h"
#include "../core/Player.h"

namespace dropa::platform {

// WASAPI(共有モード)で鳴らす。停止中は音声スレッドも出力も持たないので、CPU を使わない。
class WasapiEngine : public IAudioEngine {
public:
    explicit WasapiEngine(IErrorLog& log) : log_(log) { player_.enableLookahead(); }
    ~WasapiEngine() override {
        stop();
        closePreview();
    }

    bool play(double from) override;
    void stop() override;
    bool isPlaying() const override { return playing_; }
    void setBpm(double bpm) override { player_.setBpm(bpm); }
    std::vector<TrackWave> takeWaves() override { return player_.takeWaves(); }
    void resetWaves() override { player_.resetWaves(); }
    bool wavesPending() const override { return player_.wavesPending(); }
    int loading() const override { return playing_ ? player_.loading() : -1; }
    void setClickEnabled(bool enabled) override { player_.metronome().setClickEnabled(enabled); }
    long long beat() const override { return player_.metronome().beat(); }
    void setNotes(std::vector<PlayNote> notes) override { player_.setNotes(std::move(notes)); }
    void setMix(Mix mix) override { player_.setMix(std::move(mix)); }
    Levels takeLevels() override { return player_.takeLevels(); }
    void audition(const PlayNote& note, double seconds, Mix mix) override;

private:
    // finished が true になるまで、source の音を既定の出力先へ流す
    void stream(Player& source, std::atomic<bool>* playing, const std::function<bool()>& finished,
                std::promise<bool> started);
    bool previewIdle();
    void closePreview();

    IErrorLog& log_;
    Player player_;
    std::thread thread_;
    std::atomic<bool> quit_{false};
    std::atomic<bool> playing_{false};
    unsigned long long pressed_ = 0;       // 再生を頼まれた時刻
    std::atomic<long long> soundAfter_{-1};  // そこから音が出るまでのミリ秒(停止する時にログへ)

    // 試し聞きは、再生とは別の出力で鳴らす(再生の動きを変えないため)。しばらく使わなければ閉じる
    Player preview_;
    std::thread previewThread_;
    std::mutex previewMutex_;
    bool previewAlive_ = false;            // previewMutex_ で守る
    unsigned long long previewUntil_ = 0;  // 同上
    std::atomic<bool> previewQuit_{false};
};

}  // namespace dropa::platform
