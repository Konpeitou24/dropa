#pragma once
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "../core/IErrorLog.h"
#include "Packaged.h"
#include "Places.h"

namespace dropa::platform {

// exe の隣の logs\error.log に追記する(Store 版は %LOCALAPPDATA%\Dropa\logs)。大きくなったら1世代だけ残して作り直す
class FileLog : public IErrorLog {
public:
    FileLog() {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const auto folder = (isPackaged() ? appDataFolder() : std::filesystem::path(exe).parent_path()) / L"logs";
        path_ = folder / L"error.log";
        std::error_code ignored;
        std::filesystem::create_directories(folder, ignored);
        if (std::filesystem::file_size(path_, ignored) > kMaxBytes && !ignored) {
            std::filesystem::rename(path_, folder / L"error.old.log", ignored);
        }
    }

    void write(const std::string& where, const std::string& detail) override {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        char time[32];
        std::snprintf(time, sizeof time, "%04d-%02d-%02d %02d:%02d:%02d", now.wYear, now.wMonth, now.wDay,
                      now.wHour, now.wMinute, now.wSecond);
        const std::lock_guard<std::mutex> lock(mutex_);  // 音声のスレッドからも書く
        std::ofstream(path_, std::ios::app) << time << " [" << where << "] " << detail << '\n';
    }

private:
    static constexpr std::uintmax_t kMaxBytes = 512 * 1024;
    std::filesystem::path path_;
    std::mutex mutex_;
};

}  // namespace dropa::platform
