#pragma once
// 画面に落とされたファイルの場所を、命令に足す。場所は画面のスクリプトからは分からない
#include <WebView2.h>
#include <wrl.h>

#include <nlohmann/json.hpp>
#include <string>

#include "WebViewText.h"

namespace dropa {

inline std::string withDroppedPaths(ICoreWebView2WebMessageReceivedEventArgs* args, const std::string& message) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> more;
    ComPtr<ICoreWebView2ObjectCollectionView> objects;
    UINT32 count = 0;
    if (FAILED(args->QueryInterface(IID_PPV_ARGS(&more))) || FAILED(more->get_AdditionalObjects(&objects)) || !objects ||
        FAILED(objects->get_Count(&count)) || !count) {
        return message;
    }
    nlohmann::json command = nlohmann::json::parse(message, nullptr, false);
    if (!command.is_object()) return message;
    nlohmann::json paths = nlohmann::json::array();
    for (UINT32 i = 0; i < count; ++i) {
        ComPtr<IUnknown> object;
        ComPtr<ICoreWebView2File> file;
        LPWSTR path = nullptr;
        if (SUCCEEDED(objects->GetValueAtIndex(i, &object)) && object && SUCCEEDED(object.As(&file)) &&
            SUCCEEDED(file->get_Path(&path)) && path) {
            paths.push_back(narrow(path));
        }
        CoTaskMemFree(path);
    }
    command["paths"] = std::move(paths);
    return command.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace dropa
