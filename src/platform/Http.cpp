#include "Http.h"

#include <windows.h>

#include <bcrypt.h>
#include <winhttp.h>

#include <memory>
#include <vector>

namespace dropa::platform {
namespace {

using Internet = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

}  // namespace

int httpsGet(const std::string& url,
             const std::function<bool(const char*, std::size_t, unsigned long long)>& sink) {
    const std::wstring wide(url.begin(), url.end());  // URL は ASCII だけ
    URL_COMPONENTS parts{sizeof parts};
    wchar_t host[256]{}, path[2048]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return 0;

    // GitHub は利用者名(User-Agent)のない要求を断る
    Internet session(WinHttpOpen(L"Dropa", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0),
                     &WinHttpCloseHandle);
    if (!session) return 0;
    WinHttpSetTimeouts(session.get(), 10000, 10000, 10000, 15000);
    Internet connection(WinHttpConnect(session.get(), host, parts.nPort, 0), &WinHttpCloseHandle);
    if (!connection) return 0;
    Internet request(WinHttpOpenRequest(connection.get(), L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE),
                     &WinHttpCloseHandle);
    if (!request || !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return 0;
    }

    DWORD status = 0, bytes = sizeof status;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &bytes,
                        nullptr);
    if (status != 200) return static_cast<int>(status);

    wchar_t length[32]{};
    DWORD lengthBytes = sizeof length;
    unsigned long long total = 0;
    if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH, nullptr, length, &lengthBytes, nullptr)) {
        total = _wcstoui64(length, nullptr, 10);
    }

    std::vector<char> buffer(64 * 1024);
    unsigned long long received = 0;
    for (;;) {
        DWORD read = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &read)) return 0;
        if (!read) break;
        received += read;
        if (!sink(buffer.data(), read, total)) return 0;
    }
    return total && received != total ? 0 : 200;
}

std::string sha256Hex(const std::wstring& file) {
    const HANDLE in = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return {};
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[32]{};
    bool ok = BCRYPT_SUCCESS(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0));
    std::vector<unsigned char> buffer(64 * 1024);
    for (DWORD read = 1; ok && read;) {
        ok = ReadFile(in, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) &&
             (!read || BCRYPT_SUCCESS(BCryptHashData(hash, buffer.data(), read, 0)));
    }
    ok = ok && BCRYPT_SUCCESS(BCryptFinishHash(hash, digest, sizeof digest, 0));
    if (hash) BCryptDestroyHash(hash);
    CloseHandle(in);
    std::string text;
    if (!ok) return text;
    constexpr char digits[] = "0123456789abcdef";
    for (const unsigned char byte : digest) {
        text += digits[byte >> 4];
        text += digits[byte & 15];
    }
    return text;
}

}  // namespace dropa::platform
