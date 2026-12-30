#pragma once
#include <windows.h>

#include "../viewmodel/IAutoSaver.h"

namespace dropa::platform {

// 最後の変更から一定時間たつとウィンドウへ WM_TIMER を送る
class AutoSaveTimer : public IAutoSaver {
public:
    static constexpr UINT_PTR kId = 1;
    static constexpr UINT kDelayMs = 2000;
    static constexpr ULONGLONG kMaxMs = 15000;  // 操作が続いても、これより長くは待たせない

    explicit AutoSaveTimer(HWND window) : window_(window) {}
    void schedule() override {  // 呼ぶたびに延びる。ただし最初の変更から kMaxMs まで
        const ULONGLONG now = GetTickCount64();
        if (!since_) since_ = now;
        if (now - since_ < kMaxMs - kDelayMs) SetTimer(window_, kId, kDelayMs, nullptr);
    }
    void cancel() override {
        KillTimer(window_, kId);
        since_ = 0;
    }

private:
    HWND window_;
    ULONGLONG since_ = 0;
};

}  // namespace dropa::platform
