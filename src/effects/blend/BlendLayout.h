#pragma once
// Dropa Blend の画面の配置。710x120 を基準に、窓の大きさに合わせて縮め広げして中央に置く
#include <algorithm>

#include "Rack.h"
#include "RackArt.h"

namespace dropa::fx::blend {

constexpr int kViewWidth = 710, kViewHeight = static_cast<int>(kRackHeight);

struct BlendLayout {
    Place place;  // 原点は 710x290 の面の左上(この段は y が 170 から)
    D2D1_RECT_F bypass;
    BlendLayout(float w, float h) {
        const float u = (std::min)(w / kViewWidth, h / kRackHeight);
        place = {(w - kViewWidth * u) / 2, (h - kRackHeight * u) / 2 - kRackTop * u, u};
        bypass = place.at(42, 178, 14, 14);
    }
};

}  // namespace dropa::fx::blend
