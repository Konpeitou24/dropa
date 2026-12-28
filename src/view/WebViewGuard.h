#pragma once
#include <WebView2.h>
#include <objbase.h>
#include <wrl.h>

#include <string_view>

namespace dropa {

// 画面は自分の ui フォルダだけ。よそのページへの移動と、新しい窓は開かせない
inline void keepInsideUi(ICoreWebView2* webview) {
    using Microsoft::WRL::Callback;
    EventRegistrationToken token{};
    webview->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                if (FAILED(args->get_Uri(&uri)) || !uri || std::wstring_view(uri).rfind(L"https://dropa.ui/", 0) != 0) {
                    args->put_Cancel(TRUE);
                }
                CoTaskMemFree(uri);
                return S_OK;
            })
            .Get(),
        &token);
    webview->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                args->put_Handled(TRUE);
                return S_OK;
            })
            .Get(),
        &token);
}

}  // namespace dropa
