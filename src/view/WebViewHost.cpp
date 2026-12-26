#include "WebViewHost.h"

#include <shlobj.h>

#include <filesystem>

#include "../platform/LangJa.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace dropa {
namespace {

std::string narrow(const wchar_t* text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(size - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring toWide(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 1) return {};
    std::wstring out(size - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    return out;
}

std::filesystem::path exeFolder() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::filesystem::path(path).parent_path();
}

// 画面の設定(テーマなど)の保存先
std::filesystem::path userDataFolder() {
    PWSTR appData = nullptr;
    std::filesystem::path folder = exeFolder();
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appData))) {
        folder = std::filesystem::path(appData) / L"Dropa";
    }
    CoTaskMemFree(appData);
    return folder;
}

}  // namespace

bool WebViewHost::create(HWND window, CommandHandler onCommand) {
    window_ = window;
    onCommand_ = std::move(onCommand);

    const HRESULT started = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userDataFolder().c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
                if (FAILED(result) || !environment) {
                    fail(lang::kWebViewStartFailed);
                    return S_OK;
                }
                environment->CreateCoreWebView2Controller(
                    window_,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this](HRESULT created, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(created) || !controller) {
                                fail(lang::kWebViewCreateFailed);
                                return S_OK;
                            }
                            onControllerCreated(controller);
                            return S_OK;
                        })
                        .Get());
                return S_OK;
            })
            .Get());
    return SUCCEEDED(started);
}

void WebViewHost::onControllerCreated(ICoreWebView2Controller* controller) {
    controller_ = controller;
    controller_->get_CoreWebView2(&webview_);

    ComPtr<ICoreWebView2Settings> settings;
    webview_->get_Settings(&settings);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);

    // CSS の app-region: drag でウィンドウを掴んで動かせるようにする
    ComPtr<ICoreWebView2Settings9> settings9;
    if (SUCCEEDED(settings.As(&settings9))) {
        settings9->put_IsNonClientRegionSupportEnabled(TRUE);
    }

    ComPtr<ICoreWebView2_3> webview3;
    if (FAILED(webview_.As(&webview3))) {
        fail(lang::kWebViewOutdated);
        return;
    }
    // exe の隣の ui フォルダだけを画面として読み込む
    webview3->SetVirtualHostNameToFolderMapping(
        L"dropa.ui", (exeFolder() / L"ui").c_str(),
        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);

    EventRegistrationToken token{};
    webview_->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                LPWSTR message = nullptr;
                if (SUCCEEDED(args->TryGetWebMessageAsString(&message)) && message) {
                    onCommand_(narrow(message));
                }
                CoTaskMemFree(message);
                return S_OK;
            })
            .Get(),
        &token);

    // 画面の部品が落ちた時も記録する
    webview_->add_ProcessFailed(
        Callback<ICoreWebView2ProcessFailedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                args->get_ProcessFailedKind(&kind);
                log_.write("webview", "process failed, kind " + std::to_string(static_cast<int>(kind)));
                return S_OK;
            })
            .Get(),
        &token);

    resize();
    webview_->Navigate(L"https://dropa.ui/index.html");
}

void WebViewHost::resize() {
    if (!controller_) return;
    RECT bounds{};
    GetClientRect(window_, &bounds);
    controller_->put_Bounds(bounds);
}

void WebViewHost::setVisible(bool visible) {
    if (controller_) controller_->put_IsVisible(visible ? TRUE : FALSE);
}

void WebViewHost::close() {
    if (controller_) controller_->Close();
    controller_.Reset();
    webview_.Reset();
}

void WebViewHost::send(const std::string& json) {
    if (webview_) webview_->PostWebMessageAsJson(toWide(json).c_str());
}

void WebViewHost::fail(const wchar_t* message) {
    log_.write("webview", narrow(message));
    MessageBoxW(window_, message, lang::kAppName, MB_ICONERROR);
    DestroyWindow(window_);
}

}  // namespace dropa
