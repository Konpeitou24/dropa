#pragma once
#include "../common/Effect.h"

namespace dropa::fx::gain {

enum Id { kGain, kBypass, kCount };  // 番号は曲に保存されるので、足すのは後ろへ

constexpr double kRange = 24.0;  // 上下の幅(dB)。つまみの真ん中が 0 dB
inline double gainDb(double v) { return (v - 0.5) * 2.0 * kRange; }
inline double gainValue(double db) { return db / (2.0 * kRange) + 0.5; }
inline double asIs(double v) { return v; }

inline const ParamSpec kParams[kCount] = {
    {u"Gain", u"dB", 0.5, 0, false, gainDb, gainValue, 1},
    {u"Bypass", u"", 0.0, 1, true, asIs, asIs, 0},
};

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::gain
