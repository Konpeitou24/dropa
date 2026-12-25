#include "WindowFrame.h"

#include <dwmapi.h>

namespace dropa::frame {

void apply(HWND window) {
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}

LRESULT calcClientArea(HWND window, WPARAM wParam, LPARAM lParam) {
    if (!wParam) return DefWindowProcW(window, WM_NCCALCSIZE, wParam, lParam);

    auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
    const LONG top = params->rgrc[0].top;
    // 左右と下は標準の枠(サイズ変更用)を残し、上のタイトルバーだけ取り除く
    const LRESULT result = DefWindowProcW(window, WM_NCCALCSIZE, wParam, lParam);
    params->rgrc[0].top = top;
    if (IsZoomed(window)) {
        // 最大化中は枠の分だけ画面外にはみ出すので、その分を下げる
        const UINT dpi = GetDpiForWindow(window);
        params->rgrc[0].top += GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
                               GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    }
    return result;
}

bool runCommand(HWND window, const std::string& command) {
    if (command.rfind("window ", 0) != 0) return false;
    const std::string action = command.substr(7);

    if (action == "minimize") {
        ShowWindow(window, SW_MINIMIZE);
    } else if (action == "toggleMaximize") {
        ShowWindow(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
    } else if (action == "close") {
        PostMessageW(window, WM_CLOSE, 0, 0);
    } else if (action == "resizeTop" && !IsZoomed(window)) {
        ReleaseCapture();
        PostMessageW(window, WM_NCLBUTTONDOWN, HTTOP, 0);
    }
    return true;
}

}  // namespace dropa::frame
