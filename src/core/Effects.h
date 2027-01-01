#pragma once

namespace dropa {

constexpr int kEffectBlock = 512;  // EffectUnit に1回で渡す長さの上限

// インサートに差すエフェクトの差し込み口。VST3 はこれを実装して Player に渡す
class EffectUnit {
public:
    virtual ~EffectUnit() = default;
    // 音声スレッドの外で。出力の速さに合わせて場所を確保し、余韻を消す
    virtual void prepare(double sampleRate) = 0;
    // 音声スレッドから。確保しない。left と right をその場で差し替える
    virtual void process(double bpm, float* left, float* right, int frames) noexcept = 0;
};

}  // namespace dropa
