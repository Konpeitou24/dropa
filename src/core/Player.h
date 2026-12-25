#pragma once
#include <array>
#include <mutex>
#include <vector>

#include "Metronome.h"
#include "Schedule.h"

namespace dropa {

// 再生中の音を作る。メトロノームと仮音源を混ぜる。OS に依存しないのでそのままテストできる。
class Player {
public:
    Metronome& metronome() { return metronome_; }
    const Metronome& metronome() const { return metronome_; }

    void start(double sampleRate);
    void setNotes(std::vector<PlayNote> notes);  // 画面側のスレッドから。再生中でも差し替えられる
    void render(float* interleaved, int frames, int channels);

private:
    struct Voice {
        bool active = false;
        double phase = 0.0;  // 1周が1.0
        double step = 0.0;
        double end = 0.0;  // 鳴り終える拍
        double age = 0.0;  // 秒
        double level = 0.0;
    };

    void takePending();
    void startVoice(const PlayNote& note);
    float synthSample(double position);

    Metronome metronome_;
    std::array<Voice, 32> voices_{};
    std::vector<PlayNote> notes_;  // 音声スレッドが使う
    std::size_t next_ = 0;
    double sampleRate_ = 48000.0;

    std::mutex mutex_;
    std::vector<PlayNote> pending_;
    bool changed_ = false;
};

}  // namespace dropa
