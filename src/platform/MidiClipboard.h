#pragma once
// クリップボードのファイル(エクスプローラーのコピーと同じ形)で MIDI ファイルを受け渡す
#include <windows.h>
#include <shlobj.h>

#include <cstring>
#include <cwchar>
#include <filesystem>
#include <string>

namespace dropa::platform {

inline bool copyFileToClipboard(HWND window, const std::filesystem::path& file) {
    const std::wstring text = file.wstring() + std::wstring(1, L'\0');  // 一覧の終わりは 0 が2つ
    const SIZE_T size = sizeof(DROPFILES) + (text.size() + 1) * sizeof(wchar_t);
    const HGLOBAL memory = GlobalAlloc(GHND, size);
    if (!memory) return false;
    auto* head = static_cast<DROPFILES*>(GlobalLock(memory));
    if (!head) {
        GlobalFree(memory);
        return false;
    }
    head->pFiles = sizeof(DROPFILES);
    head->fWide = TRUE;
    std::memcpy(head + 1, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(memory);
    if (OpenClipboard(window)) {
        const bool done = EmptyClipboard() && SetClipboardData(CF_HDROP, memory);
        CloseClipboard();
        if (done) return true;
    }
    GlobalFree(memory);
    return false;
}

// コピーされているのが MIDI ファイルなら、その場所(最初の1つ)。違えば空
inline std::filesystem::path midiOnClipboard(HWND window) {
    std::filesystem::path found;
    if (!IsClipboardFormatAvailable(CF_HDROP) || !OpenClipboard(window)) return found;
    if (const auto drop = static_cast<HDROP>(GetClipboardData(CF_HDROP))) {
        const UINT count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < count && found.empty(); ++i) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
            DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size() + 1));
            const std::wstring extension = std::filesystem::path(path).extension().wstring();
            if (_wcsicmp(extension.c_str(), L".mid") == 0 || _wcsicmp(extension.c_str(), L".midi") == 0) found = path;
        }
    }
    CloseClipboard();
    return found;
}

}  // namespace dropa::platform
