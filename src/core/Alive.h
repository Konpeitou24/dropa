#pragma once
// 時間のかかる仕事の区切りで「まだ動いている」と知らせる。知らせ方は外から入れる(テストでは何もしない)
namespace dropa {

inline void (*onAlive)() = nullptr;

inline void alive() {
    if (onAlive) onAlive();
}

}  // namespace dropa
