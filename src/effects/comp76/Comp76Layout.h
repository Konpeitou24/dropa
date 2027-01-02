#pragma once
// 画面の配置。710x290 を基準に、窓の大きさに合わせて縮め広げして中央に置く。上の 170 がコンプ、下は blend の段
#include <d2d1.h>

#include <algorithm>
#include <array>

#include "../blend/Rack.h"
#include "Comp76Params.h"

namespace dropa::fx::comp76 {

struct Layout {
    float u, left, top;
    std::array<hw::Knob, 4> knobs;
    D2D1_RECT_F meter, meters[4], ratios[kRatios];
    Layout(float w, float h) {
        u = (std::min)(w / 710.0f, h / 290.0f);
        left = (w - 710 * u) / 2;
        top = (h - 290 * u) / 2;
        knobs = {knob(100, 96, 38, kInput, hw::Cap::Big), knob(228, 96, 38, kOutput, hw::Cap::Big),
                 knob(330, 50, 16, kAttack, hw::Cap::Small), knob(330, 128, 16, kRelease, hw::Cap::Small)};
        meter = place().at(434, 22, 156, 76);
        for (int i = 0; i < 4; ++i) meters[i] = place().at(610, 26.0f + i * 22, 40, 22);
        // 上から 20、12、8、4 を詰めて並べ、少し空けて全押し。押せる所はボタンと横の字
        for (int r = 0; r < kAll; ++r) ratios[r] = place().at(376, 92.0f - r * 22, 38, 22);
        ratios[kAll] = place().at(376, 124, 38, 22);
    }
    blend::Place place() const { return {left, top, u}; }
    hw::Knob knob(float x, float y, float r, int id, hw::Cap cap) const { return {left + x * u, top + y * u, r * u, id, cap}; }
};

}  // namespace dropa::fx::comp76
