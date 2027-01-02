#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "../common/Effect.h"

namespace dropa::fx::eq {

constexpr int kBands = 24;  // VST3 はつまみの数を先に決めるので、上限を置く
enum Field { kOn, kType, kChannel, kFreq, kGain, kQ, kFields };
// 番号は曲に保存されるので、足すのは後ろへ。kSlope から先はバンドごとのカットの切れ方
enum Id { kOutput = kBands * kFields, kBypass, kSlope, kOversample = kSlope + kBands, kView, kCount };
enum Type { kBell, kLowShelf, kHighShelf, kLowCut, kHighCut, kNotch, kTypes };
// 山が出るアナログ風、素直な 12・24・48dB/oct、直角に近い切り方
enum Slope { kAnalog, kDb12, kDb24, kDb48, kBrick, kSlopes };
constexpr int kOversamples = 4;  // 1、2、4、8倍
inline int stagesOf(double v) { return static_cast<int>(std::lround(v * (kOversamples - 1))); }
inline double stagesValue(double s) { return s / (kOversamples - 1); }
inline double stagesPlain(double v) { return stagesOf(v); }
// グラフの上下の端の dB。見え方だけで、音は変わらない
constexpr double kRanges[] = {3, 6, 9, 12, 18, 24};
constexpr int kRangeCount = 6;
inline int rangeOf(double v) { return static_cast<int>(std::lround(v * (kRangeCount - 1))); }
inline double rangeValue(double i) { return i / (kRangeCount - 1); }
inline double rangePlain(double v) { return rangeOf(v); }
inline bool isCut(int type) { return type == kLowCut || type == kHighCut; }
enum Channel { kStereo, kMid, kSide, kLeft, kRight, kChannels };

inline int id(int band, int field) { return band * kFields + field; }

inline double freqHz(double v) { return 20.0 * std::pow(1000.0, v); }  // 20Hz〜20kHz
inline double freqValue(double hz) { return std::log((std::max)(20.0, hz) / 20.0) / std::log(1000.0); }
inline double gainDb(double v) { return v * 48.0 - 24.0; }
inline double gainValue(double db) { return (db + 24.0) / 48.0; }
inline double qOf(double v) { return 0.1 * std::pow(180.0, v); }  // 0.1〜18
inline double qValue(double q) { return std::log((std::max)(0.1, q) / 0.1) / std::log(180.0); }
inline int typeOf(double v) { return static_cast<int>(std::lround(v * (kTypes - 1))); }
inline double typeValue(double t) { return t / (kTypes - 1); }
inline int channelOf(double v) { return static_cast<int>(std::lround(v * (kChannels - 1))); }
inline double channelValue(double c) { return c / (kChannels - 1); }
inline int slopeOf(double v) { return static_cast<int>(std::lround(v * (kSlopes - 1))); }
inline double slopeValue(double s) { return s / (kSlopes - 1); }
inline double slopePlain(double v) { return slopeOf(v); }
inline double typePlain(double v) { return typeOf(v); }
inline double channelPlain(double v) { return channelOf(v); }
inline double asIs(double v) { return v; }

inline const ParamSpec* params() {
    static std::vector<std::u16string> names;
    static const std::vector<ParamSpec> list = [] {
        static const char16_t* fields[kFields] = {u"On", u"Type", u"Channel", u"Freq", u"Gain", u"Q"};
        std::vector<ParamSpec> out;
        names.reserve(kBands * (kFields + 1));  // 名前の置き場所を動かさない
        for (int band = 0; band < kBands; ++band) {
            const std::string number = std::to_string(band + 1);
            const ParamSpec specs[kFields] = {
                {u"", u"", 0.0, 1, false, asIs, asIs, 0},
                {u"", u"", 0.0, kTypes - 1, false, typePlain, typeValue, 0},
                {u"", u"", 0.0, kChannels - 1, false, channelPlain, channelValue, 0},
                {u"", u"Hz", freqValue(1000.0), 0, false, freqHz, freqValue, 0},
                {u"", u"dB", 0.5, 0, false, gainDb, gainValue, 1},
                {u"", u"", qValue(1.0), 0, false, qOf, qValue, 2},
            };
            for (int f = 0; f < kFields; ++f) {
                names.push_back(u"Band " + std::u16string(number.begin(), number.end()) + u" " + fields[f]);
                out.push_back(specs[f]);
                out.back().title = names.back().c_str();
            }
        }
        out.push_back({u"Output", u"dB", 0.5, 0, false, gainDb, gainValue, 1});
        out.push_back({u"Bypass", u"", 0.0, 1, true, asIs, asIs, 0});
        for (int band = 0; band < kBands; ++band) {
            const std::string number = std::to_string(band + 1);
            names.push_back(u"Band " + std::u16string(number.begin(), number.end()) + u" Slope");
            out.push_back({names.back().c_str(), u"", 0.0, kSlopes - 1, false, slopePlain, slopeValue, 0});
        }
        out.push_back({u"Oversampling", u"", stagesValue(1), kOversamples - 1, false, stagesPlain, stagesValue, 0});
        out.push_back({u"Graph Range", u"", rangeValue(1), kRangeCount - 1, false, rangePlain, rangeValue, 0});
        return out;
    }();
    return list.data();
}

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::eq
