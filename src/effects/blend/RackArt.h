#pragma once
// 下の段(色付けのミキサー)の面。座標は 710x290 の面で、この段は y が 170 から 290
#include "../common/Hardware.h"

namespace dropa::fx::blend {

constexpr float kRackTop = 170.0f, kRackHeight = 120.0f;

// alone は、この段だけのプラグイン(上のコンプが無い)
hw::Rgb shadeRack(float x, float y, float px, float py, float u, bool alone);
// 両端の立ち上がりと、段の境目の影。上の段の地にも掛ける
hw::Rgb shadeEdges(hw::Rgb c, float x, float y);

}  // namespace dropa::fx::blend
