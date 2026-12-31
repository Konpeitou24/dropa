#pragma once
#include <array>
#include <memory>
#include <string>

#include "Effect.h"

namespace dropa {

// エフェクトの音の処理。余韻などの状態を持つので、差した1つにつき1個作る
class EffectUnit {
public:
    virtual ~EffectUnit() = default;
    // 音声スレッドの外で。出力の速さに合わせて場所を確保し、余韻を消す
    virtual void prepare(double sampleRate) = 0;
    // 音声スレッドから。確保しない。values が変われば、その場で効く
    virtual void process(const std::array<double, 4>& values, double bpm, float* left, float* right, int frames) noexcept = 0;
};

std::unique_ptr<EffectUnit> makeEffect(const std::string& type, double sampleRate);

// 音が止んでから、聞こえなくなるまでの秒数
double effectTail(const Effect& effect, double bpm);

}  // namespace dropa
