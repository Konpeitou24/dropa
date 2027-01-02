#pragma once
#include <cmath>
#include <memory>

#include "../common/Effect.h"

namespace dropa::fx::blend {

// 番号は曲に保存されるので、足すのは後ろへ
enum Id { kMix, kTransformer, kSaturation, kPressure, kTrueOut, kAuto, kBypass, kCount };

inline double outDb(double v) { return v * 48.0 - 24.0; }
inline double outValue(double db) { return (db + 24.0) / 48.0; }
inline double percent(double v) { return v * 100.0; }
inline double percentValue(double p) { return p / 100.0; }
inline double same(double v) { return v; }

inline const ParamSpec* params() {
    static const ParamSpec list[kCount] = {
        {u"Mix", u"%", 1.0, 0, false, percent, percentValue, 0},
        {u"Transformer", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"Saturation", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"Pressure", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"True Out", u"dB", 0.5, 0, false, outDb, outValue, 1},
        {u"Auto Gain", u"", 0.0, 1, false, same, same, 0},
        {u"Bypass", u"", 0.0, 1, true, same, same, 0},
    };
    return list;
}

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::blend
