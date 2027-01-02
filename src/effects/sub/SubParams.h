#pragma once
#include <memory>

#include "../common/Effect.h"

namespace dropa::fx::sub {

// 番号は曲に保存されるので、足すのは後ろへ
enum Id { kLevel, kBoost, kBypass, kCount };
// ランプに出す、作った低音の高さ
constexpr int kLamps = 4;
constexpr double kLampHz[kLamps] = {28, 34, 40, 50};

inline double levelGain(double v) { return v * v * 2.0; }  // 最大 +6dB
inline double levelPlain(double v) { return v * 10.0; }
inline double levelValue(double p) { return p / 10.0; }
inline double boostDb(double v) { return v * 10.0; }
inline double boostValue(double db) { return db / 10.0; }
inline double same(double v) { return v; }

inline const ParamSpec* params() {
    static const ParamSpec list[kCount] = {
        {u"Sub Level", u"", 0.5, 0, false, levelPlain, levelValue, 1},
        {u"Low Boost", u"dB", 0.0, 0, false, boostDb, boostValue, 1},
        {u"Bypass", u"", 0.0, 1, true, same, same, 0},
    };
    return list;
}

std::unique_ptr<Dsp> makeDsp();

}  // namespace dropa::fx::sub
