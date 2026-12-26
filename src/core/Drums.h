#pragma once
#include "Project.h"

// ドラムサンプラーの決まり。段の並びと名前は画面側(ui/drums.js)が持つ
namespace dropa::drums {

// 自分の音を足した楽器に使う高さ。内蔵の音は無い(画面側の ui/drums.js と合わせる)
constexpr int kFirstCustom = 84;
constexpr int kLastCustom = 107;

bool isPad(int pitch);                      // 段がある高さか
bool chokes(int pitch, int ringing);        // pitch を鳴らすと ringing が止まるか(ハイハット)
bool isCymbal(int pitch);                   // 手で止められるか
SamplePtr builtin(int pitch);               // 内蔵の音(ファイルが無くても鳴る)
double seconds(const Sample& sample);       // 聞こえる長さ(末尾の無音は数えない)

}  // namespace dropa::drums
