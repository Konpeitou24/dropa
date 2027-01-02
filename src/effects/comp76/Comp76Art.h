#pragma once
// 画面の面とつまみを1画素ずつ塗る(金属の筋、塗装の削り跡、光と影)。描画の API には依存しない
#include <vector>

namespace dropa::fx::comp76 {

struct Picture {
    int width = 0, height = 0;
    std::vector<unsigned> pixels;  // 乗算済みの BGRA
};

// 710x290 の面を 1 単位 u 画素で塗る。left、top は窓の中で 710x290 を置く位置(画素)
Picture paintFace(int width, int height, float u, float left, float top);

enum class Cap { Big, Small, Lower };

// つまみ1つ。radius は胴の半径(画素)、value は 0〜1。dim は触れない時の暗さ
// OVER のランプ。radius はガラスの半径
Picture paintLamp(float radius, bool lit);
Picture paintKnob(float radius, double value, Cap cap, bool dim);

}  // namespace dropa::fx::comp76
