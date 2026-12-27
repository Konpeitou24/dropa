#pragma once
#include <windows.h>
#include <wrl.h>

#include <string>

#include "WebView2.h"
#include "WebViewHost.h"

namespace dropa {

// 音源のパネルを映す別ウィンドウ。タイトルバーは無く、クリックしても本体を手前(操作中)のままにする。
// 本体の画面とパネルの画面の間は、文字列を中継するだけ
class PanelWindow {
public:
    PanelWindow(HWND owner, WebViewHost& main, IErrorLog& log) : owner_(owner), main_(main), log_(log) {}
    bool command(const std::string& command);  // 本体の画面からの "panel ..." なら処理して true
    void follow();                             // 本体が動いたら、一緒に動く
    void close();
    HWND handle() const { return window_; }

private:
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void create();
    void onControllerCreated(ICoreWebView2Controller* controller);
    void onMessage(const std::string& message);
    void send(const std::string& json);
    void show();
    void place(int x, int y);
    void placeDefault();

    HWND owner_;
    WebViewHost& main_;
    IErrorLog& log_;
    HWND window_ = nullptr;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
    std::string state_;  // 映す内容。画面の準備ができる前の分も覚えておく
    bool ready_ = false, wanted_ = false, placed_ = false;
    bool drum_ = false;  // 映しているのがドラムの画面か
    POINT offset_{};     // 本体の左上からの位置
    POINT dragFrom_{}, dragCursor_{};
};

}  // namespace dropa
