#pragma once
#include <cmath>
#include <memory>

#include "../common/Effect.h"

namespace dropa::fx::comp76 {

// 番号は曲に保存されるので、足すのは後ろへ
enum Id { kInput, kOutput, kAttack, kRelease, kRatio, kBypass, kView, kSend, kTransformer, kSaturation, kPressure, kTrueOut, kAuto, kCount };
enum Ratio { k4, k8, k12, k20, kAll, kRatios };

inline double inputDb(double v) { return v * 48.0 - 12.0; }
inline double inputValue(double db) { return (db + 12.0) / 48.0; }
inline double outputDb(double v) { return v * 48.0 - 24.0; }
inline double outputValue(double db) { return (db + 24.0) / 48.0; }
// つまみは 1〜7。7 が一番速い
inline double dial(double v) { return 1.0 + v * 6.0; }
inline double dialValue(double p) { return (p - 1.0) / 6.0; }
inline double attackSeconds(double v) { return 800e-6 * std::pow(20.0 / 800.0, v); }
inline double releaseSeconds(double v) { return 1.1 * std::pow(0.05 / 1.1, v); }
inline int ratioOf(double v) { return static_cast<int>(std::lround(v * (kRatios - 1))); }
inline double ratioValue(double r) { return r / (kRatios - 1); }
// つまみの向き(時計の針の何時か)を値にする。回る範囲は 7時半から 4時半
inline double clockValue(double hour) { return ((hour < 6 ? hour + 12 : hour) - 7.5) / 9.0; }
inline double ratioPlain(double v) { return ratioOf(v); }
inline double viewPlain(double v) { return std::lround(v * 2); }
inline double viewValue(double p) { return p / 2; }
inline double same(double v) { return v; }
inline double percent(double v) { return v * 100.0; }
inline double percentValue(double p) { return p / 100.0; }

inline const ParamSpec* params() {
    static const ParamSpec list[kCount] = {
        {u"Input", u"dB", 0.25, 0, false, inputDb, inputValue, 1},
        {u"Output", u"dB", 0.5, 0, false, outputDb, outputValue, 1},
        {u"Attack", u"", clockValue(10), 0, false, dial, dialValue, 1},
        {u"Release", u"", clockValue(2), 0, false, dial, dialValue, 1},
        {u"Ratio", u"", 0.0, kRatios - 1, false, ratioPlain, ratioValue, 0},
        {u"Bypass", u"", 0.0, 1, true, same, same, 0},
        {u"Meter", u"", 0.0, 2, false, viewPlain, viewValue, 0},
        {u"Send", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"Transformer", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"Saturation", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"Pressure", u"%", 0.0, 0, false, percent, percentValue, 0},
        {u"True Out", u"dB", 0.5, 0, false, outputDb, outputValue, 1},
        {u"Auto Gain", u"", 0.0, 1, false, same, same, 0},
    };
    return list;
}

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::comp76
