#pragma once
// 曲の波形から、テンポと最初の拍の位置を推定する
#include <optional>

#include "Sample.h"

namespace dropa {

struct TempoGuess {
    double bpm;
    double firstBeat;  // 最初の拍の位置。秒
};

// 拍がはっきりしない音や、短すぎる音は空を返す。調べるのは頭の3分まで
std::optional<TempoGuess> findTempo(const Sample& sample);

}  // namespace dropa
