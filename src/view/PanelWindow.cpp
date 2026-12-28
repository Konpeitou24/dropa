#include "PanelWindow.h"
#include "WebViewGuard.h"

#include <algorithm>
#include <dwmapi.h>

#include "WebViewText.h"

using Microsoft::WRL::Callback;

namespace dropa {
namespace {

constexpr wchar_t kClass[] = L"DropaPanelWindow";
constexpr int kDrumWidth = 840;
constexpr int kWidth = 736;  // 96dpi の時の幅。高さは筐体の比(12:5)
constexpr DWORD kCornerAttribute = 33;  // DWMWA_WINDOW_CORNER_PREFERENCE (古い SDK には無い)
constexpr DWORD kRoundCorner = 2;       // DWMWCP_ROUND
constexpr UINT_PTR kRevealTimer = 1;    // 描けた知らせが来ない時も、この後には見せる
constexpr UINT kRevealWait = 4000;    // 初回は GPU の準備に数秒かかることがあるので、長めに待つ

// 隠したまま(cloak)にすると、窓は出ていても画面には映らない
void cloak(HWND window, BOOL on) { DwmSetWindowAttribute(window, DWMWA_CLOAK, &on, sizeof on); }

}  // namespace

bool PanelWindow::command(const std::string& command) {
    if (command.rfind("panel ", 0) != 0) return false;
    const std::string action = command.substr(6);
    if (action.rfind("show ", 0) == 0) {
        state_ = action.substr(5);
        wanted_ = true;
        const bool drum = state_.find("\"kind\":\"drum\"") != std::string::npos;
        const bool resize = drum != drum_;  // 窓は使い回すので、映す筐体が替わったら大きさも替える
        drum_ = drum;
        if (!window_) create();
        else if (ready_) {
            if (resize && IsWindowVisible(window_)) {  // 大きさを替える間も、描けるまで隠す
                cloak(window_, TRUE);
                SetTimer(window_, kRevealTimer, kRevealWait, nullptr);
            }
            if (resize) placeDefault();
            if (!IsWindowVisible(window_)) show();
            send(state_);
        }
    } else if (action == "hide") {
        wanted_ = false;
        if (window_) ShowWindow(window_, SW_HIDE);
    } else if (action == "led") {
        if (ready_) send("{\"type\":\"led\"}");
    }
    return true;
}

void PanelWindow::create() {
    if (!main_.environment()) return;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = procedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = kClass;
    RegisterClassW(&windowClass);

    // WS_POPUP: 枠もタイトルバーも無い。持ち主がいるので本体より手前に出て、最小化も一緒
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"DR-808 BASS", WS_POPUP, 0, 0, 1, 1,
                              owner_, nullptr, instance, this);
    if (!window_) {
        log_.write("panel", "window not created, error " + std::to_string(GetLastError()));
        return;
    }
    const DWORD corner = kRoundCorner;
    DwmSetWindowAttribute(window_, kCornerAttribute, &corner, sizeof corner);
    const BOOL still = TRUE;  // 現れる時の Windows の効果は使わない
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &still, sizeof still);
    placeDefault();

    main_.environment()->CreateCoreWebView2Controller(
        window_, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                     [this](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                         if (FAILED(result) || !controller) {
                             log_.write("panel", "webview not created, code " + std::to_string(result));
                             return S_OK;
                         }
                         onControllerCreated(controller);
                         return S_OK;
                     })
                     .Get());
}

void PanelWindow::onControllerCreated(ICoreWebView2Controller* controller) {
    controller_ = controller;
    controller_->get_CoreWebView2(&webview_);

    // 画面を描く前の下地は白なので、筐体の周りと同じ暗い色にする
    Microsoft::WRL::ComPtr<ICoreWebView2Controller2> controller2;
    if (SUCCEEDED(controller_.As(&controller2))) controller2->put_DefaultBackgroundColor({255, 23, 24, 28});

    Microsoft::WRL::ComPtr<ICoreWebView2Settings> settings;
    webview_->get_Settings(&settings);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_IsZoomControlEnabled(FALSE);

    Microsoft::WRL::ComPtr<ICoreWebView2_3> webview3;
    if (FAILED(webview_.As(&webview3))) return;
    webview3->SetVirtualHostNameToFolderMapping(L"dropa.ui", (exeFolder() / L"ui").c_str(),
                                                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
    EventRegistrationToken token{};
    webview_->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                LPWSTR message = nullptr;
                if (SUCCEEDED(args->TryGetWebMessageAsString(&message)) && message) onMessage(narrow(message));
                CoTaskMemFree(message);
                return S_OK;
            })
            .Get(),
        &token);
    RECT bounds{};
    GetClientRect(window_, &bounds);
    controller_->put_Bounds(bounds);
    keepInsideUi(webview_.Get());
    webview_->Navigate(L"https://dropa.ui/panel.html");
}

void PanelWindow::onMessage(const std::string& message) {
    if (message.rfind("{", 0) == 0) return main_.send(message);  // 操作は本体の画面へ
    if (message == "ready") {
        ready_ = true;
        if (wanted_) show();
        send(state_);
    } else if (message.rfind("took ", 0) == 0) {
        log_.write("panel", "drawn in " + message.substr(5) + " ms");
    } else if (message == "drawn") {
        cloak(window_, FALSE);
        KillTimer(window_, kRevealTimer);
    } else if (message == "drag") {
        RECT box{};
        GetWindowRect(window_, &box);
        dragFrom_ = {box.left, box.top};
        GetCursorPos(&dragCursor_);
    } else if (message == "move") {
        POINT cursor{};
        GetCursorPos(&cursor);
        place(dragFrom_.x + cursor.x - dragCursor_.x, dragFrom_.y + cursor.y - dragCursor_.y);
    }
}

void PanelWindow::send(const std::string& json) {
    if (webview_ && !json.empty()) webview_->PostWebMessageAsJson(toWide(json).c_str());
}

void PanelWindow::show() {
    if (controller_) controller_->put_IsVisible(TRUE);
    cloak(window_, TRUE);  // 中身が描けてから見せる
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    SetTimer(window_, kRevealTimer, kRevealWait, nullptr);
}

void PanelWindow::place(int x, int y) {
    SetWindowPos(window_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT owner{};
    GetWindowRect(owner_, &owner);
    offset_ = {x - owner.left, y - owner.top};
}

// 本体の下の中央に置く
void PanelWindow::placeDefault() {
    // ドラムは実機のような 100:78、808 は 12:5
    int width = MulDiv(drum_ ? kDrumWidth : kWidth, GetDpiForWindow(owner_), 96);
    MONITORINFO monitor{sizeof(monitor)};
    if (GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor)) {  // 小さい画面でははみ出さない大きさに
        const RECT& work = monitor.rcWork;
        width = std::min<int>({width, (work.right - work.left) * 94 / 100, (work.bottom - work.top) * 94 / 100 * (drum_ ? 100 : 10) / (drum_ ? 78 : 7)});
    }
    const int height = drum_ ? width * 78 / 100 : width * 5 / 12;
    RECT owner{};
    GetWindowRect(owner_, &owner);
    SetWindowPos(window_, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    place(owner.left + (owner.right - owner.left - width) / 2, owner.bottom - height - MulDiv(24, GetDpiForWindow(owner_), 96));
    placed_ = true;
}

void PanelWindow::follow() {
    if (!window_ || !placed_ || IsIconic(owner_)) return;
    RECT owner{}, box{};
    GetWindowRect(owner_, &owner);
    GetWindowRect(window_, &box);
    OffsetRect(&box, owner.left + offset_.x - box.left, owner.top + offset_.y - box.top);
    if (!MonitorFromRect(&box, MONITOR_DEFAULTTONULL)) return placeDefault();  // どの画面にも映らなくなる時
    SetWindowPos(window_, nullptr, box.left, box.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void PanelWindow::close() {
    if (controller_) controller_->Close();
    controller_.Reset();
    webview_.Reset();
    if (window_) DestroyWindow(window_);
    window_ = nullptr;
}

LRESULT CALLBACK PanelWindow::procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
    }
    auto* self = reinterpret_cast<PanelWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;  // クリックは受けるが、手前(操作中)は本体のまま
    case WM_TIMER:
        cloak(window, FALSE);
        KillTimer(window, kRevealTimer);
        return 0;
    case WM_SIZE:
        if (self && self->controller_) {
            RECT bounds{};
            GetClientRect(window, &bounds);
            self->controller_->put_Bounds(bounds);
        }
        return 0;
    case WM_DPICHANGED: {  // 拡大率の違う画面へ移ったら、大きさを合わせる
        const RECT* next = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(window, nullptr, next->left, next->top, next->right - next->left, next->bottom - next->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_SYSCOMMAND:  // Alt+F4。閉じたことを本体に伝えて、隠すだけにする
        if ((wParam & 0xFFF0) != SC_CLOSE) return DefWindowProcW(window, message, wParam, lParam);
        if (self) self->main_.send("{\"type\":\"panel\",\"action\":\"close\"}");
        return 0;
    case WM_CLOSE:  // 外からの終了の合図(ビルド前の taskkill)は、このパネルに届くことがある。本体へ回す
        if (self) PostMessageW(self->owner_, WM_CLOSE, 0, 0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

}  // namespace dropa
