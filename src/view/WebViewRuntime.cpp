#include "WebViewRuntime.h"

#include <filesystem>
#include <string>

namespace dropa {
namespace {

// 常用版ランタイムの登録先
constexpr wchar_t kRuntimeKey[] =
    L"Software\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";

// ランタイムのフォルダー。利用者ごとの導入を先に見る
std::filesystem::path runtimeFolder() {
    for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        wchar_t value[MAX_PATH]{};
        DWORD bytes = sizeof value - sizeof(wchar_t);
        if (RegGetValueW(root, kRuntimeKey, L"EBWebView", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY, nullptr, value,
                         &bytes) == ERROR_SUCCESS) {
            return value;
        }
    }
    return {};
}

}  // namespace

HRESULT createWebViewEnvironment(const wchar_t* userDataFolder,
                                 ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* handler) {
    const std::filesystem::path folder = runtimeFolder();
    if (folder.empty()) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    // 読み込んだまま使い続けるので、解放はしない
    const HMODULE client = LoadLibraryExW((folder / L"EBWebView" / L"x64" / L"EmbeddedBrowserWebView.dll").c_str(),
                                          nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!client) return HRESULT_FROM_WIN32(GetLastError());
    // 公開されていない入口。引数は、実行中の版を確かめるか、ランタイムの種類(0 = 導入済み)、以降は公開 API と同じ
    using Create = HRESULT(STDMETHODCALLTYPE*)(bool, int, PCWSTR, IUnknown*,
                                               ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    const auto create = reinterpret_cast<Create>(GetProcAddress(client, "CreateWebViewEnvironmentWithOptionsInternal"));
    if (!create) return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    return create(true, 0, userDataFolder, nullptr, handler);
}

}  // namespace dropa
