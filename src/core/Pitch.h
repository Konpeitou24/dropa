#pragma once
#include <vector>

#include "Sample.h"

namespace dropa {

// 録った声の音程。高さは MIDI の番号で、小数のまま持つ(マス目に丸めない)
struct PitchNote {
    int from, to;   // コマ
    float center;   // 高さの中央値
};
struct PitchTrack {
    static constexpr double kHop = 0.01;  // 1コマの秒数
    std::vector<float> pitch;             // コマごと。0 は声の無い所
    std::vector<PitchNote> notes;
};

PitchTrack analyzePitch(const Sample& sample);  // 単音の声や楽器向け。和音は測れない

// 塊1つ分の直し方
struct Tune {
    int note = 0;          // PitchTrack::notes の番号
    float shift = 0.0f;    // 手で動かした分(半音)
    float correct = 0.0f;  // 近い音へ寄せる 0〜1
    float flat = 0.0f;     // 揺れをならす 0〜1
    int key = 0;           // 直した場所のキー(主音 0=C 〜 11)
    float smooth = 0.0f;   // 音の出入りのしゃくりと細かい震えをならす 0〜1
};

// 寄せ先。はっきり歌っている半音はそのまま活かし、迷う高さはキーの音階かブルーノートへ
float targetPitch(float pitch, int key);
float tunedCenter(const PitchNote& note, const Tune& tune);

// 音程を直した音の波形を作る。元は変えない
std::vector<float> retune(const Sample& sample, const PitchTrack& track, const std::vector<Tune>& tunes);

}  // namespace dropa
