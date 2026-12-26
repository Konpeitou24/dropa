#pragma once
#include <cstddef>

namespace dropa {

// 音を出す頼み。offset は、そのまとまりの先頭から数えたサンプル位置
struct NoteEvent {
    int offset;
    int pitch;
    bool on;
};

// 外部の音源の差し込み口。VST3 はこれを実装して Player に渡す
class IInstrument {
public:
    virtual ~IInstrument() = default;

    // 画面側のスレッドから。音を作り始める前の支度と、残っている音の後始末
    virtual void prepare(double sampleRate, int maxFrames) = 0;
    virtual void reset() = 0;

    // 音声スレッドから。待たない・確保しない・例外を投げない。left と right は 0 で渡される
    virtual void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept = 0;
};

}  // namespace dropa
