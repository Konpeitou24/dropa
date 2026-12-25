#pragma once
#include <windows.h>

#include "../viewmodel/IAutoSaver.h"

namespace dropa::platform {

// 最後の変更から一定時間たつとウィンドウへ WM_TIMER を送る
class AutoSaveTimer : public IAutoSaver {
public:
    static constexpr UINT_PTR kId = 1;
    static constexpr UINT kDelayMs = 2000;

    explicit AutoSaveTimer(HWND window) : window_(window) {}
    void schedule() override { SetTimer(window_, kId, kDelayMs, nullptr); }  // 呼ぶたびに延びる
    void cancel() override { KillTimer(window_, kId); }

private:
    HWND window_;
};

}  // namespace dropa::platform
