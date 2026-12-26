#pragma once
#include <atomic>
#include <future>
#include <thread>

#include "../audio/IAudioEngine.h"
#include "../core/IErrorLog.h"
#include "../core/Player.h"

namespace dropa::platform {

// WASAPI(共有モード)で鳴らす。停止中は音声スレッドも出力も持たないので、CPU を使わない。
class WasapiEngine : public IAudioEngine {
public:
    explicit WasapiEngine(IErrorLog& log) : log_(log) {}
    ~WasapiEngine() override { stop(); }

    bool play(double from) override;
    void stop() override;
    bool isPlaying() const override { return playing_; }
    void setBpm(double bpm) override { player_.metronome().setBpm(bpm); }
    void setClickEnabled(bool enabled) override { player_.metronome().setClickEnabled(enabled); }
    long long beat() const override { return player_.metronome().beat(); }
    void setNotes(std::vector<PlayNote> notes) override { player_.setNotes(std::move(notes)); }
    void setMix(Mix mix) override { player_.setMix(std::move(mix)); }
    Levels takeLevels() override { return player_.takeLevels(); }

private:
    void run(std::promise<bool> started);

    IErrorLog& log_;
    Player player_;
    std::thread thread_;
    std::atomic<bool> quit_{false};
    std::atomic<bool> playing_{false};
};

}  // namespace dropa::platform
