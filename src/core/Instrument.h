#pragma once
#include <cstddef>

namespace dropa {

// 打鍵の強さ(0〜1)。指定が無い時の値(MIDI の 100)。内蔵の音は、この強さで今までと同じ大きさになる
constexpr float kNormalVelocity = 100.0f / 127.0f;

// 音を出す頼み。offset は、そのまとまりの先頭から数えたサンプル位置
struct NoteEvent {
    int offset;
    int pitch;
    bool on;
    float velocity = kNormalVelocity;
    bool pedal = false;  // true ならダンパーペダル。on が踏む/離す(pitch は使わない)
};

// 外部の音源の差し込み口。VST3 はこれを実装して Player に渡す
class IInstrument {
public:
    virtual ~IInstrument() = default;

    // 画面側のスレッドから。音を作り始める前の支度と、残っている音の後始末
    virtual void prepare(double sampleRate, int maxFrames) = 0;
    virtual bool broken() const noexcept { return false; }  // 落ちて音が出せない(reset で戻ることがある)
    virtual void reset() = 0;
    virtual void setTempo(double) {}
    virtual void setOffline(bool) {}  // 実時間より遅くても待てる作り方(先読み専用の音源に使う)。prepare の前に

    // 音声スレッドから。待たない・確保しない・例外を投げない。left と right は 0 で渡される
    virtual void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept = 0;
};

}  // namespace dropa
