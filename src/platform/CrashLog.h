#pragma once
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <exception>

#include "../core/IErrorLog.h"

namespace dropa::platform {

// 捕まえられない落ち方も、落ちる前に一行残す
inline IErrorLog* crashLog = nullptr;

inline LONG WINAPI onCrash(EXCEPTION_POINTERS* info) {
    if (crashLog) {
        const auto address = static_cast<const char*>(info->ExceptionRecord->ExceptionAddress);
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               address, &module)) {
            GetModuleFileNameA(module, name, MAX_PATH);
        }
        char text[MAX_PATH + 64];
        std::snprintf(text, sizeof text, "code 0x%08lX at %s+0x%llX", info->ExceptionRecord->ExceptionCode, name,
                      static_cast<unsigned long long>(address - reinterpret_cast<const char*>(module)));
        crashLog->write("crash", text);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

inline void watchCrashes(IErrorLog& log) {
    crashLog = &log;
    SetUnhandledExceptionFilter(onCrash);
    std::set_terminate([] {
        if (crashLog) crashLog->write("crash", "std::terminate");
        std::abort();
    });
}

}  // namespace dropa::platform
