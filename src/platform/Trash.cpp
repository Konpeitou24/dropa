#include "Trash.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <string>

namespace dropa::platform {

bool Trash::recycle(const std::filesystem::path& file) {
    std::wstring from = file.wstring();
    from.push_back(L'\0');  // 一覧の終わりは、空の文字列
    SHFILEOPSTRUCTW operation{};
    operation.wFunc = FO_DELETE;
    operation.pFrom = from.c_str();
    // ごみ箱へ。ごみ箱の無い場所で完全に消える時だけは、Windows が確かめる
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING;
    return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
}

bool Trash::reveal(const std::filesystem::path& file) {
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(file.c_str());
    if (!item) return false;
    const HRESULT result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    ILFree(item);
    return SUCCEEDED(result);
}

}  // namespace dropa::platform
