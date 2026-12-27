#pragma once
#include <array>
#include <cstdint>

#include "Instrument.h"

namespace dropa {

// グランドピアノの物理モデル。弦の倍音を1本ずつ「減りながら回る点」として計算し(モード合成)、
// ハンマー・ダンパー・響板の響きを足す。録音は使わない
class Piano : public IInstrument {
public:
    void prepare(double sampleRate, int maxFrames) override;
    void reset() override;
    void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override;
    int sounding() const;  // 鳴っている鍵の数

private:
    static constexpr int kVoices = 48;
    static constexpr int kOsc = 128;  // 倍音 64 本 × 2(すぐ消える分と、長く残る分)
    static constexpr int kLines = 8;  // 響きを作る遅延の本数
    static constexpr int kLineSize = 8192;

    struct Voice {
        bool active = false;
        bool down = false;     // 鍵を押している
        bool damping = false;  // ダンパーが下りた
        int pitch = 0;
        int count = 0;  // 計算している発振器の数。4の倍数
        std::uint32_t age = 0;
        float ramp = 0.0f;  // 出だしのプツッを消す
        float left = 0.0f, right = 0.0f;
        float thump = 0.0f, thumpDecay = 0.0f, thumpLow = 0.0f, thumpCut = 0.0f;  // ハンマーの打音
        alignas(16) std::array<float, kOsc> re{}, im{}, cos{}, sin{}, gain{}, damper{};
    };

    void strike(int pitch, float velocity);
    void release(int pitch);
    void pedal(bool down);
    void render(float* left, float* right, int frames) noexcept;
    void body(float* left, float* right, int frames) noexcept;
    void trim(Voice& voice) const;  // 聞こえなくなった倍音と声を外す
    float noise();

    double rate_ = 48000.0;
    std::array<Voice, kVoices> voices_{};
    bool pedal_ = false;
    std::uint32_t clock_ = 0;
    std::uint32_t seed_ = 0x2545F491u;

    std::array<std::array<float, kLineSize>, kLines> lines_{};
    std::array<int, kLines> length_{};
    std::array<float, kLines> feedback_{}, damped_{};
    int cursor_ = 0;
};

}  // namespace dropa
