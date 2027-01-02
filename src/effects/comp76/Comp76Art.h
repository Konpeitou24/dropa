#pragma once
// コンプの面。上の段を塗り、下の段は blend の面を使う
#include "../common/Hardware.h"

namespace dropa::fx::comp76 {

// 710x290 の面を 1 単位 u 画素で塗る。left、top は窓の中で面を置く位置(画素)
hw::Picture paintFace(int width, int height, float u, float left, float top);

}  // namespace dropa::fx::comp76
