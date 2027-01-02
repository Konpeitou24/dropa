#pragma once
#include <array>
#include <vector>

#include "Project.h"
#include "Schedule.h"

// ギターのトラックの MIDI を、弦で弾く音に読み替える。中身はただの MIDI で、高さの帯ごとに役目がある。
//   C4〜      メロディ(打ち込んだ高さのまま)
//   C2〜B3    コード(重なった音から、押さえ方を選ぶ。鳴らすのは弦とストラム)
//   C1〜A1    6弦〜1弦を1本ずつ弾く。B1 はストラム
//   C#1 指弾き / Eb1 ピック / F#1 ミュート / G#1 ブリッジミュート / Bb1 解放(置いた所から切り替わる)
//   B0 スライド / A0 ハンマリング・プリング / G0 ハーモニクス(重なる音だけ)
//   F0 半音 / E0 全音 / D0 戻し / C0 ビブラート(重なる音を曲げる)
namespace dropa {

namespace guitar {
inline constexpr int kOpen[6] = {40, 45, 50, 55, 59, 64};
inline constexpr int kFrets = 22;
inline constexpr int kChordLow = 36, kMelodyLow = 60;
inline constexpr int kStringKeys[6] = {24, 26, 28, 29, 31, 33};
inline constexpr int kStrumKey = 35;
inline constexpr int kFinger = 25, kPick = 27, kMute = 30, kBridge = 32, kRing = 34;
inline constexpr int kSlide = 23, kHammer = 21, kHarmonics = 19;
inline constexpr int kHalf = 17, kWhole = 16, kRelease = 14, kVibrato = 12;
// PlayNote::style のビット
enum Style { Finger = 1, Muted = 2, Bridged = 4, Slid = 8, Hammered = 16, Harmonic = 32 };
}  // namespace guitar

// 押さえ方。6弦から順のフレット。-1 は鳴らさない
using Shape = std::array<int, 6>;

// pitches(コードの構成音。いちばん低い音がベース)の押さえ方を、低いフレット順に最大5つ
std::vector<Shape> guitarShapes(const std::vector<int>& pitches);

struct GuitarChord {
    double start = 0.0, end = 0.0;
    std::vector<Shape> shapes;
    int pick = 0;  // 使う形の番号
};

// コードの帯の音から、区間ごとの押さえ方を作る。コードの一番低い音の technique(1〜5)で形を選べる。
// 0 なら、前のコードから指の移動が少ない形
std::vector<GuitarChord> guitarChords(const Project& project, const Track& track);

// 弦に割り当て終わった音(走り・もたりやストラムの幅は、まだ付いていない)
std::vector<PlayNote> guitarPlay(const Project& project, const Track& track);

}  // namespace dropa
