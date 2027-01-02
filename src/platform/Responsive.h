#pragma once
// 読み込みで画面のスレッドが塞がっても、Windows に「応答なし」とされないようにする
#include <windows.h>

#include "../core/Alive.h"

namespace dropa::platform {

// 画面のスレッドで一度だけ呼ぶ
inline void keepResponsive() {
    static DWORD screen = 0;
    screen = GetCurrentThreadId();
    onAlive = [] {
        if (GetCurrentThreadId() != screen) return;
        MSG message;  // 覗くだけで応答になる。取り出さないので、操作は後でまとめて届く
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    };
}

}  // namespace dropa::platform
