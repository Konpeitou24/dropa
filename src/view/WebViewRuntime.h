#pragma once
#include <wrl.h>

#include <WebView2.h>

namespace dropa {

// Windows に入っている WebView2 ランタイムで環境を作る。
// SDK の読み込み部品(WebView2LoaderStatic.lib)はソースがなく、GPL の ASIO SDK と一緒に配れないので使わない。
HRESULT createWebViewEnvironment(const wchar_t* userDataFolder,
                                 ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* handler);

}  // namespace dropa
