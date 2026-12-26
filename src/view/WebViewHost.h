#pragma once
#include <windows.h>
#include <wrl.h>

#include <functional>
#include <string>

#include "WebView2.h"
#include "../core/IErrorLog.h"
#include "../viewmodel/IViewChannel.h"

namespace dropa {

// View: WebView2 を1枚持ち、画面との文字列のやり取りだけを担当する。
class WebViewHost : public IViewChannel {
public:
    using CommandHandler = std::function<void(const std::string&)>;

    explicit WebViewHost(IErrorLog& log) : log_(log) {}
    bool create(HWND window, CommandHandler onCommand);
    void resize();
    void setVisible(bool visible);  // 最小化中は描画を止めて軽くする
    void close();
    void send(const std::string& json) override;

private:
    void onControllerCreated(ICoreWebView2Controller* controller);
    void fail(const wchar_t* message);

    IErrorLog& log_;
    HWND window_ = nullptr;
    CommandHandler onCommand_;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
};

}  // namespace dropa
