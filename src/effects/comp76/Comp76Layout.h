#pragma once
// 画面の配置。600x260 を基準に、窓の大きさに合わせて縮め広げして中央に置く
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
    Knob knobs[4];
    D2D1_RECT_F meter, views[2], ratios[kRatios], bypass, over;
    Layout(float w, float h) {
        u = (std::min)(w / 600.0f, h / 260.0f);
        left = (w - 600 * u) / 2;
        top = (h - 260 * u) / 2;
        knobs[0] = knob(80, 100, 36, kInput);
        knobs[1] = knob(198, 100, 36, kOutput);
        knobs[2] = knob(310, 66, 18, kAttack);
        knobs[3] = knob(310, 154, 18, kRelease);
        meter = at(370, 28, 196, 112);
        views[0] = at(426, 146, 40, 20);
        views[1] = at(470, 146, 40, 20);
        for (int r = 0; r < kRatios; ++r) ratios[r] = at(370.0f + r * 40, 200, 36, 24);
        bypass = at(262, 210, 44, 24);
        over = at(220, 214, 30, 30);
    }
    D2D1_RECT_F at(float x, float y, float w, float h) const {
        return D2D1::RectF(left + x * u, top + y * u, left + (x + w) * u, top + (y + h) * u);
    }
    Knob knob(float x, float y, float r, int id) const { return {left + x * u, top + y * u, r * u, id}; }
};

}  // namespace dropa::fx::comp76
