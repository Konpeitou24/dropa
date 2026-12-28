#pragma once
#include <windows.h>
#include <appmodel.h>

namespace dropa::platform {

// Microsoft Store 版(MSIX)として入っているか。置き場は書き換えられず、更新は Store が行う
inline bool isPackaged() {
    UINT32 length = 0;
    return GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
}

}  // namespace dropa::platform
