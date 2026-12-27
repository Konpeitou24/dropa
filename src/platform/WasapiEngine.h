#pragma once
#include <atomic>
#include <functional>
#include <future>
#include <mutex>
#include <thread>

#include "../audio/IAudioEngine.h"
#include "../core/DiskCache.h"
#include "../core/IErrorLog.h"
#include "../core/Player.h"

namespace dropa::platform {

// WASAPI(共有モード)で鳴らす。停止中は音声スレッドも出力も持たないので、CPU を使わない。
class WasapiEngine : public IAudioEngine {
public:
    // cacheFolder は先読みした音を残す場所。version が違えば、残した音は使わない
    WasapiEngine(IErrorLog& log, std::filesystem::path cacheFolder, std::string version)
        : log_(log), disk_(std::move(cacheFolder), std::move(version)) {
        player_.enableLookahead();
        player_.setDiskCache(&disk_);
    }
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
    bool timedOut() const override { return playing_ && player_.timedOut(); }
    void setCacheOptions(bool everyTrack, std::uint64_t capBytes, double waitSeconds) override {
        disk_.configure(everyTrack, capBytes);
        player_.setWaitSeconds(waitSeconds);
    }
    std::uint64_t cacheBytes() override { return disk_.usage(); }
    void clearCache() override { disk_.clear(); }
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
    DiskCache disk_;  // player_ より先に作り、後に壊す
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
