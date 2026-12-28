#pragma once
#include <functional>
#include <string>

namespace dropa::platform {

// HTTPS の GET。届いた分ずつ sink へ渡す(false を返すと中止)。戻り値は HTTP の状態番号、通信の失敗は 0
int httpsGet(const std::string& url,
             const std::function<bool(const char* data, std::size_t size, unsigned long long total)>& sink);

std::string sha256Hex(const std::wstring& file);  // 読めなければ空

}  // namespace dropa::platform
