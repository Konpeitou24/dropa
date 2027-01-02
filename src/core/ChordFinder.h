#pragma once
// 曲の波形から、拍ごとの和音を推定する
#include <vector>

#include "Sample.h"

namespace dropa {

constexpr int kNotes = 60;     // 調べる高さの数
constexpr int kLowNote = 36;   // 一番低い高さ(MIDI)

// 短い区切りごとの、鳴っている高さの強さ。BPM が変わっても使い回せる
struct NoteFrames {
    double hop = 0.0;  // 区切りの間隔。秒
    std::vector<float> values;  // 区切り × kNotes
};

struct BeatChord {
    int beat;   // プロジェクトの拍
    int bass;   // 一番下の音(0 = C)
    int mask;   // 和音の音(ビット0 = C)
};

// 倍音は元の音の分として数え直す
NoteFrames analyzeNotes(const Sample& sample);
// 曲の頭が start 拍にある時の、拍ごとの和音。分からない拍は入れない
std::vector<BeatChord> chordsPerBeat(const NoteFrames& notes, double start, double bpm);

}  // namespace dropa
