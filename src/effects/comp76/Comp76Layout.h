#pragma once
// 画面の配置。710x340 を基準に、窓の大きさに合わせて縮め広げして中央に置く。上の 170 がコンプ、下が別の色のミキサー
#include <d2d1.h>

#include <algorithm>

#include "Comp76Params.h"

namespace dropa::fx::comp76 {

struct Knob {
    float x, y, radius;
    int id;
};

struct Layout {
    float u, left, top;
    Knob knobs[9];
    D2D1_RECT_F meter, meters[4], ratios[kRatios], over, automatic, levels;
    Layout(float w, float h) {
        u = (std::min)(w / 710.0f, h / 340.0f);
        left = (w - 710 * u) / 2;
        top = (h - 340 * u) / 2;
        knobs[0] = knob(100, 96, 38, kInput);
        knobs[1] = knob(228, 96, 38, kOutput);
        knobs[2] = knob(330, 50, 16, kAttack);
        knobs[3] = knob(330, 128, 16, kRelease);
        knobs[4] = knob(140, 240, 21, kSend);
        knobs[5] = knob(212, 282, 21, kTransformer);
        knobs[6] = knob(294, 282, 21, kSaturation);
        knobs[7] = knob(368, 282, 21, kPressure);
        knobs[8] = knob(442, 240, 23, kTrueOut);
        automatic = at(482, 229, 26, 22);
        levels = at(516, 216, 104, 48);
        meter = at(434, 22, 156, 76);
        for (int i = 0; i < 4; ++i) meters[i] = at(610, 26.0f + i * 22, 40, 22);
        // 上から 20、12、8、4 を詰めて並べ、少し空けて全押し。押せる所はボタンと横の字
        for (int r = 0; r < kAll; ++r) ratios[r] = at(376, 92.0f - r * 22, 38, 22);
        ratios[kAll] = at(376, 124, 38, 22);
        over = at(630, 227, 28, 30);
    }
    D2D1_RECT_F at(float x, float y, float w, float h) const {
        return D2D1::RectF(left + x * u, top + y * u, left + (x + w) * u, top + (y + h) * u);
    }
    Knob knob(float x, float y, float r, int id) const { return {left + x * u, top + y * u, r * u, id}; }
};

}  // namespace dropa::fx::comp76
