#pragma once
#include <algorithm>
#include <memory>

#include "../common/Effect.h"

namespace dropa::fx::oneknob {

// 番号は曲に保存されるので、足すのは後ろへ
enum Id { kAmount, kOtt, kSoftHigh, kBypass, kCount };
constexpr int kStages = 4;

inline double percent(double v) { return v * 100.0; }
inline double percentValue(double p) { return p / 100.0; }
inline double same(double v) { return v; }

// 段の効き具合(0〜1)。25 ごとに1段ずつ増え、増えた段は少しずつ強くなる
inline double stageAmount(double amount, int stage) { return std::clamp(amount * kStages - stage, 0.0, 1.0); }

inline const ParamSpec* params() {
    static const ParamSpec list[kCount] = {
        {u"Comp", u"%", 0.25, 0, false, percent, percentValue, 0},
        {u"OTT", u"", 0.0, 1, false, same, same, 0},
        {u"Soft High", u"", 0.0, 1, false, same, same, 0},
        {u"Bypass", u"", 0.0, 1, true, same, same, 0},
    };
    return list;
}

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::oneknob
