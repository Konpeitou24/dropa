#pragma once
// 画面の配置。360x420 を基準に、窓の大きさに合わせて縮め広げして中央に置く
#include <algorithm>

#include "../common/Canvas.h"

namespace dropa::fx::oneknob {

constexpr int kViewWidth = 360, kViewHeight = 420;

struct Layout {
    float u, left, top;
    float x, y, knob;  // 大きなつまみの中心と半径
    D2D1_RECT_F natural, ott, soft;
    Layout(float w, float h) {
        u = (std::min)(w / kViewWidth, h / kViewHeight);
        left = (w - kViewWidth * u) / 2;
        top = (h - kViewHeight * u) / 2;
        x = left + 180 * u;
        y = top + 192 * u;
        knob = 84 * u;
        natural = at(34, 352, 112, 38);
        ott = at(146, 352, 84, 38);
        soft = at(240, 352, 92, 38);
    }
    D2D1_RECT_F at(float px, float py, float w, float h) const {
        return D2D1::RectF(left + px * u, top + py * u, left + (px + w) * u, top + (py + h) * u);
    }
    bool onKnob(float px, float py) const {
        const float r = knob + 30 * u;
        return (px - x) * (px - x) + (py - y) * (py - y) <= r * r;
    }
};

}  // namespace dropa::fx::oneknob
