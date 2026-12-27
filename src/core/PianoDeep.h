#pragma once

namespace dropa {

// 低い鍵の測定値は、公開の場所には置かない。kDeepReady が false の間、低い鍵も計算の音で鳴る。
// 値を使う時は、このファイルを同じ形の中身に差し替える(commit しない)。
constexpr bool kDeepReady = false;
constexpr int kDeepKeys[5] = {25, 29, 33, 37, 41};
constexpr int kDeepPartials = 120;
constexpr float kDeepData[2][5][120][11] = {};  // [弱く / 強く][鍵][倍音]

}  // namespace dropa
