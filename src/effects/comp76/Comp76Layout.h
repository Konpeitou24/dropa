#pragma once
// 画面の配置。670x370 を基準に、窓の大きさに合わせて縮め広げして中央に置く。上の 240 がコンプ、下が別の色のミキサー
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
    D2D1_RECT_F meter, views[2], ratios[kRatios], bypass, over, automatic, levels;
    Layout(float w, float h) {
        u = (std::min)(w / 670.0f, h / 370.0f);
        left = (w - 670 * u) / 2;
        top = (h - 370 * u) / 2;
        knobs[0] = knob(100, 122, 40, kInput);
        knobs[1] = knob(228, 122, 40, kOutput);
        knobs[2] = knob(330, 68, 18, kAttack);
        knobs[3] = knob(330, 164, 18, kRelease);
        knobs[4] = knob(164, 202, 12, kSend);
        knobs[5] = knob(106, 316, 21, kTransformer);
        knobs[6] = knob(196, 316, 21, kSaturation);
        knobs[7] = knob(286, 316, 21, kPressure);
        knobs[8] = knob(404, 316, 23, kTrueOut);
        automatic = at(448, 305, 26, 22);
        levels = at(492, 292, 104, 48);
        meter = at(434, 38, 156, 108);
        views[0] = at(598, 62, 36, 20);
        views[1] = at(598, 82, 36, 20);
        // 上から 20、12、8、4 を詰めて並べ、少し空けて全押し。押せる所はボタンと横の字
        for (int r = 0; r < kAll; ++r) ratios[r] = at(377, 118.0f - r * 22, 46, 22);
        ratios[kAll] = at(377, 152, 46, 22);
        bypass = at(606, 164, 32, 22);
        over = at(600, 306, 30, 30);
    }
    D2D1_RECT_F at(float x, float y, float w, float h) const {
        return D2D1::RectF(left + x * u, top + y * u, left + (x + w) * u, top + (y + h) * u);
    }
    Knob knob(float x, float y, float r, int id) const { return {left + x * u, top + y * u, r * u, id}; }
};

}  // namespace dropa::fx::comp76
