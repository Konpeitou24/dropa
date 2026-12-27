#pragma once
#include "Project.h"

#include <vector>

// ドラムのパッドごとの音作り(LEVEL / PITCH / ATTACK / DECAY / RELEASE / SEND / MOD の AMOUNT と RATE)。値はすべて 0〜1
namespace dropa::drums {

// 鳴らす音: 読み込んだ音(無ければ内蔵の音)に、そのパッドのつまみを掛けたもの。無音の段は null
SamplePtr padSound(const Track& track, int pitch);

// つまみを掛けた音を作る。元の音は変えない
SamplePtr shaped(const Sample& source, const PadKnobs& knobs, const Resonator& resonator = kFlatResonator);

// 画面の波形。列ごとの最小と最大を交互に並べる
std::vector<float> peaks(const Sample& sample, int columns);

}  // namespace dropa::drums
