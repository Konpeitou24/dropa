#pragma once
#include <array>
#include <vector>

#include "Schedule.h"

namespace dropa {

// つまみ(0〜1): 走り・もたりの大きさ、ストラムの速さ
using GuitarKnobs = std::array<double, 2>;
inline constexpr GuitarKnobs kGuitarKnobs{0.5, 0.5};

// ギターのトラックの音(打ち込んだとおりの並び)を、弦に割り当て、ストラムと人の揺れを付ける。
// 同じ曲なら、いつも同じ結果になる
void strum(std::vector<PlayNote>& notes, const GuitarKnobs& knobs, double bpm);

}  // namespace dropa
