#pragma once
#include <algorithm>
#include <cmath>

#include "../common/Effect.h"

namespace dropa::fx::limiter {

enum Id { kGain, kCeiling, kRelease, kTruePeak, kBypass, kAutoRelease, kOversampling, kCount };  // 番号は曲に保存されるので、足すのは後ろへ

inline double gainDb(double v) { return v * 24.0; }
inline double gainValue(double db) { return db / 24.0; }
inline double ceilingDb(double v) { return v * 24.0 - 24.0; }
inline double ceilingValue(double db) { return (db + 24.0) / 24.0; }
inline double releaseMs(double v) { return std::pow(1000.0, v); }
inline double releaseValue(double ms) { return std::log((std::max)(1.0, ms)) / std::log(1000.0); }
inline double asIs(double v) { return v; }
inline int oversamplingChoice(double v) { return static_cast<int>(std::lround(v * 5.0)); }  // 0〜5
inline double oversamplingTimes(double v) { return 1 << oversamplingChoice(v); }
inline double oversamplingValue(double times) { return std::log2((std::max)(1.0, times)) / 5.0; }

inline const ParamSpec kParams[kCount] = {
    {u"Gain", u"dB", 0.0, 0, false, gainDb, gainValue, 1},
    {u"Ceiling", u"dB", 23.0 / 24.0, 0, false, ceilingDb, ceilingValue, 1},
    {u"Release", u"ms", 2.0 / 3.0, 0, false, releaseMs, releaseValue, 0},
    {u"True Peak", u"", 1.0, 1, false, asIs, asIs, 0},
    {u"Bypass", u"", 0.0, 1, true, asIs, asIs, 0},
    {u"Auto Release", u"", 0.0, 1, false, asIs, asIs, 0},
    {u"Oversampling", u"x", 0.0, 5, false, oversamplingTimes, oversamplingValue, 0},
};

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::limiter
