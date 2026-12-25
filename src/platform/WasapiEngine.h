#pragma once
#include <atomic>
#include <future>
#include <thread>

#include "../audio/IAudioEngine.h"
#include "../core/Metronome.h"

namespace dropa::platform {

// WASAPI(共有モード)で鳴らす。停止中は音声スレッドも出力も持たないので、CPU を使わない。
class WasapiEngine : public IAudioEngine {
public:
    ~WasapiEngine() override { stop(); }

    bool play() override;
    void stop() override;
    bool isPlaying() const override { return playing_; }
    void setBpm(double bpm) override { metronome_.setBpm(bpm); }
    void setClickEnabled(bool enabled) override { metronome_.setClickEnabled(enabled); }
    long long beat() const override { return metronome_.beat(); }

private:
    void run(std::promise<bool> started);

    Metronome metronome_;
    std::thread thread_;
    std::atomic<bool> quit_{false};
    std::atomic<bool> playing_{false};
};

}  // namespace dropa::platform
