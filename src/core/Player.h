#pragma once
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

#include "Metronome.h"
#include "Schedule.h"

namespace dropa {

// メーターに出す、前に読んでからの最大の大きさ
struct Levels {
    std::vector<float> channels;  // Mix の並び順
    float left = 0.0f;
    float right = 0.0f;
};

// 再生中の音を作る。メトロノームと仮音源を混ぜる。OS に依存しないのでそのままテストできる。
class Player {
public:
    Metronome& metronome() { return metronome_; }
    const Metronome& metronome() const { return metronome_; }

    void start(double sampleRate, double from = 0.0);
    void setNotes(std::vector<PlayNote> notes);  // 画面側のスレッドから。再生中でも差し替えられる
    void setMix(Mix mix);                        // 同上
    Levels takeLevels();                          // 画面側のスレッドから
    void render(float* interleaved, int frames, int channels);

private:
    struct Voice {
        bool active = false;
        double phase = 0.0;  // 1周が1.0
        double step = 0.0;
        double end = 0.0;  // 鳴り終える拍
        double age = 0.0;  // 秒
        double level = 0.0;
        int track = 0;
        float left = 1.0f, right = 1.0f;          // いまの左右の音量
        float toLeft = 1.0f, toRight = 1.0f;      // 目標(急に変えるとノイズになるので、少しずつ近づける)
        int channel = -1;
    };
    static constexpr std::size_t kMeters = 64;

    void takePending();
    void seekNotes(double position);
    void startVoice(const PlayNote& note);
    void synthSample(double position, float& left, float& right);
    void aim(Voice& voice) const;

    Metronome metronome_;
    std::array<Voice, 32> voices_{};
    std::vector<PlayNote> notes_;  // 音声スレッドが使う
    std::size_t next_ = 0;
    double sampleRate_ = 48000.0;

    std::mutex mutex_;
    std::vector<PlayNote> pending_;
    bool changed_ = false;
    Mix pendingMix_;
    bool mixChanged_ = false;
    Mix mix_;  // 音声スレッドが使う
    std::size_t channelCount_ = 0;  // 画面側が使う(メーターの数)
    float master_ = 1.0f;

    std::array<std::atomic<float>, kMeters> peaks_{};
    std::array<std::atomic<float>, 2> output_{};
};

}  // namespace dropa
