#pragma once
#include <array>
#include <atomic>
#include <cstring>
#include <string>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

#include "../audio/IAudioEngine.h"
#include "../core/DiskCache.h"
#include "../core/IErrorLog.h"
#include "../core/Player.h"
#include "../core/Recorder.h"
#include "AudioOutput.h"

namespace dropa::platform {

// 再生と試し聞きを混ぜて、選んだ出力(AudioOutput)へ流す。
// しばらく何も鳴らさなければ出力を閉じるので、停止中は CPU を使わない。
class AudioEngine : public IAudioEngine {
public:
    // cacheFolder は先読みした音を残す場所。version が違えば、残した音は使わない
    AudioEngine(IErrorLog& log, std::filesystem::path cacheFolder, std::string version)
        : log_(log), disk_(std::move(cacheFolder), std::move(version)) {
        player_.enableLookahead();
        player_.setDiskCache(&disk_);
    }
    ~AudioEngine() override { close(); }

    bool play(double from) override;
    void stop() override;
    void unload() override;
    void silence() override;
    int rate() const override { return status_.rate > 0 ? status_.rate : 48000; }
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
    void setLoop(double from, double to) override { player_.setLoop(from, to); }
    void setInstruments(const Instruments& instruments) override;
    void setReaders(const Readers& readers) override;
    void setEffectPlugins(const EffectPlugins& plugins) override;
    void pauseReading() override { player_.cancelLookahead(); }
    void setMonitoring(bool on) override;
    void setClickEnabled(bool enabled) override { player_.metronome().setClickEnabled(enabled); }
    long long beat() const override { return player_.metronome().beat(); }
    void countIn(int beats) override { player_.countIn(beats); }
    double countRemaining() const override { return playing_ ? player_.countRemaining() : 0.0; }
    double position() const override {  // 出力の遅れの分だけ戻す
        const double late = status_.latencyMs * player_.metronome().bpm() / 60000.0;
        return (std::max)(0.0, player_.metronome().now() - player_.countRemaining() - late);  // windows.h の max を避ける
    }
    void setNotes(std::vector<PlayNote> notes) override { player_.setNotes(std::move(notes)); }
    void setMix(Mix mix) override { player_.setMix(std::move(mix)); }
    Levels takeLevels() override {
        logFailures();
        return player_.takeLevels();
    }
    void audition(const PlayNote& note, double seconds, Mix mix) override;
    AudioStatus setAudio(const AudioConfig& config, bool probe) override;
    AudioStatus audioDevices(const std::string& mode) override;
    void openAudioPanel() override;
    bool startRecording() override;
    Take stopRecording() override;
    bool recording() const override { return capturing_ && inputChannels_ > 0; }
    Progress recordingProgress() override;

private:
    bool ensureOutput();  // 開いていなければ開く
    void close();
    void run(std::promise<AudioStatus> started);  // 出力のスレッド
    std::unique_ptr<AudioOutput> open(const AudioConfig& config, AudioStatus& status);
    void render(float* stereo, int frames);  // 音声のスレッドから
    void startPreview();
    void serveInput(AudioOutput& output, int rate);  // 出力のスレッドで、入力を開け閉めする
    void lendInstruments(bool toPlayer);  // 差し込み音源は、鳴らしている方の Player だけが持つ

    IErrorLog& log_;
    void logFailures() {
        if (failed_.load(std::memory_order_acquire)) {
            log_.write("audio", failure_.data());
            failed_.store(false, std::memory_order_release);
        }
        if (const std::string error = player_.takeError(); !error.empty()) log_.write("read-ahead", error.c_str());
    }
    std::array<char, 200> failure_{};
    std::atomic<bool> failed_{false};
    DiskCache disk_;  // player_ より先に作り、後に壊す
    Player player_;
    Player preview_;  // 試し聞き用(再生の動きを変えないため)
    Instruments instruments_;
    EffectPlugins effects_;
    std::atomic<bool> monitor_{false};

    AudioConfig config_;  // 出力のスレッドが無い間だけ変える
    AudioStatus status_;
    std::thread thread_;
    std::mutex lifeMutex_;                 // alive_ と keepUntil_
    bool alive_ = false;                   // 出力が開いている
    unsigned long long keepUntil_ = 0;     // 鳴らしていなくても、ここまでは開けておく
    std::mutex mixMutex_;                  // player_ / preview_ を鳴らしてよいかの切り替え
    std::atomic<bool> playing_{false};
    std::atomic<bool> previewOn_{false};
    std::atomic<bool> quit_{false};
    std::atomic<bool> panel_{false};
    std::vector<float> previewBuffer_;
    Recorder recorder_;                      // mixMutex_ で守る
    AudioOutput* input_ = nullptr;           // 入力を開いている出力。mixMutex_ で守る
    std::vector<float> heard_;               // 音声のスレッドだけ
    std::atomic<bool> capturing_{false};
    std::atomic<int> inputRequest_{0};       // 1 = 開く、2 = 閉じる
    std::atomic<int> inputChannels_{0};      // 開けたチャンネル数。-1 は返事待ち
    std::atomic<double> inputLatencyMs_{0.0};
    unsigned long long pressed_ = 0;         // 再生を頼まれた時刻
    std::atomic<long long> soundAfter_{-1};  // そこから音が出るまでのミリ秒(停止する時にログへ)
    long long openedAfter_ = 0;  // 押してから出力が使えるまでのミリ秒(画面側のスレッドだけ)
};

}  // namespace dropa::platform
