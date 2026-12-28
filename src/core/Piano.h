#pragma once
#include <array>
#include <cstdint>

#include "Instrument.h"

namespace dropa {

// グランドピアノの物理モデル。録音は使わない。
// ハンマーが弦を叩く力をその場で計算し、その力で弦の倍音(モード)を揺らして、響板を通して鳴らす
class Piano : public IInstrument {
public:
    void prepare(double sampleRate, int maxFrames) override;
    void reset() override;
    void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override;
    int sounding() const;  // 鳴っている鍵の数

private:
    static constexpr int kVoices = 48;
    static constexpr int kPartials = 120;
    static constexpr int kStrings = 3;
    static constexpr int kPhantoms = 32;  // 強く弾いた低音に現れる、倍音同士の和の高さ
    static constexpr int kBloom = 24;     // 胴にこもって、後からふくらむ響きの数
    static constexpr int kOsc = 640;  // 弦・幽霊倍音・胴の響き(440)と、低音の測定値(最大 528)の多い方
    static constexpr int kForce = 512;   // ハンマーが触れている間の力(サンプル数の上限)
    static constexpr int kBoard = 192;   // 響板の共鳴の数
    static constexpr int kLines = 8;     // 部屋の響きを作る遅延の本数
    static constexpr int kEarly = 8192;  // 壁・床・ふたからの最初の反射を作る長さ
    static constexpr int kLineSize = 8192;
    static constexpr int kEven = 4096;  // 響板の凸凹を打ち消す表(20Hz〜20kHz)

    struct Voice {
        bool active = false;
        bool down = false;     // 鍵を押している
        bool damping = false;  // ダンパーが下りた
        bool deep = false;       // 低音の、測定値で鳴らす声
        bool knockOnly = false;  // 打音だけを出す声(数に入れない)
        float rise = 0.0f;
        int pitch = 0;
        int count = 0;  // 計算している発振器の数。4の倍数
        std::uint32_t age = 0;
        int forceAt = 0, forceLength = 0;
        float left = 0.0f, right = 0.0f, knock = 0.0f;
        float cut = 0.0f, low1 = 0.0f, low2 = 0.0f;  // 基音より下の揺れを削る
        std::array<float, kForce> force{};
        std::array<float, kOsc> re{}, im{}, cos{}, sin{}, push{}, gain{}, gainRight{}, gainQuad{}, damper{};
        float hiss = 0.0f;  // 叩いた瞬間の雑音の大きさ
        std::uint32_t seed = 0;
        float noiseLow[2] = {}, noiseHigh[2] = {};
    };

    Voice& allocate(int pitch);
    void strike(int pitch, float velocity);
    void strikeDeep(int pitch, float velocity, float mix, double damp);
    void release(int pitch);
    void pedal(bool down);
    void render(float* left, float* right, float* knock, float* dryLeft, float* dryRight, int frames) noexcept;
    void board(float* left, float* right, const float* knock, int frames) noexcept;
    void room(float* left, float* right, int frames) noexcept;
    double boardGain(double hz) const;
    void measureBoard();         // 響板が高さごとに何倍にするかを、表にしておく
    void evenOut(Voice& voice, double from, int pitch) const;  // 響板の凸凹を打ち消して、鍵ごとの音色をそろえる
    void trim(Voice& voice) const;  // 聞こえなくなった倍音と声を外す

    double rate_ = 48000.0;
    std::array<float, kEven> even_{};
    std::array<Voice, kVoices> voices_{};
    bool pedal_ = false;
    float knockLow_ = 0.0f;
    std::uint32_t clock_ = 0;

    std::array<float, kBoard> boardRe_{}, boardIm_{}, boardReR_{}, boardImR_{}, boardCos_{}, boardSin_{}, boardIn_{}, boardLeft_{}, boardRight_{};

    std::array<std::array<float, kLineSize>, kLines> lines_{};
    std::array<int, kLines> length_{};
    std::array<float, kLines> feedback_{}, damped_{};
    int cursor_ = 0;
    std::array<float, kEarly> early_{}, earlyR_{};  // 左右を分けて持つと、鍵の位置が保たれる
    std::array<std::array<int, 4>, 2> tapAt_{};  // 左右のマイクに反射が届くまで
    int earlyCursor_ = 0;
};

}  // namespace dropa
