#include "Updater.h"

#include <windows.h>

#include <cstdio>
#include <system_error>

#include "../core/Install.h"
#include "../core/PathText.h"
#include "../core/ProjectArchive.h"
#include "Http.h"

namespace fs = std::filesystem;

namespace dropa::platform {
namespace {

constexpr const char* kLatest = "https://api.github.com/repos/Konpeitou24/dropa/releases/latest";

fs::path exePath() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}

}  // namespace

Updater::Updater(IErrorLog& log, fs::path workFolder, std::string version) : log_(log), work_(std::move(workFolder)) {
    status_.current = std::move(version);
    status_.state = status_.current.empty() ? UpdateState::Unsupported : UpdateState::Idle;
}

Updater::~Updater() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

UpdateStatus Updater::status() const {
    std::lock_guard lock(mutex_);
    return status_;
}

void Updater::set(UpdateState state) {
    std::lock_guard lock(mutex_);
    status_.state = state;
}

void Updater::check() {
    const UpdateState now = status().state;
    if (now == UpdateState::Unsupported || now == UpdateState::Checking || now == UpdateState::Downloading ||
        now == UpdateState::Ready) {
        return;
    }
    if (worker_.joinable()) worker_.join();
    set(UpdateState::Checking);
    worker_ = std::thread([this] {
        try {
            run();
        } catch (const std::exception& error) {
            log_.write("update", error.what());
            set(UpdateState::Failed);
        }
    });
}

void Updater::run() {
    std::string body;
    const int code = httpsGet(kLatest, [&](const char* data, std::size_t size, unsigned long long) {
        body.append(data, size);
        return !cancel_ && body.size() < 1024 * 1024;
    });
    if (code == 404) return set(UpdateState::Latest);  // まだ公開版がない
    const auto release = code == 200 ? parseRelease(body) : std::nullopt;
    if (!release) {
        log_.write("update", "cannot read the latest release, status " + std::to_string(code));
        return set(UpdateState::Failed);
    }
    if (!isNewerVersion(release->version, status().current)) return set(UpdateState::Latest);
    {
        std::lock_guard lock(mutex_);
        status_.next = release->version;
        status_.percent = 0;
        status_.state = UpdateState::Downloading;
    }
    set(fetch(*release) ? UpdateState::Ready : UpdateState::Failed);
}

bool Updater::fetch(const Release& release) {
    std::error_code error;
    fs::remove_all(work_, error);
    fs::create_directories(work_, error);
    const fs::path zip = work_ / L"download.zip";

    std::FILE* file = nullptr;
    if (_wfopen_s(&file, zip.c_str(), L"wb") || !file) return false;
    unsigned long long received = 0;
    const int code = httpsGet(release.url, [&](const char* data, std::size_t size, unsigned long long total) {
        received += size;
        if (total) {
            std::lock_guard lock(mutex_);
            status_.percent = static_cast<int>(received * 100 / total);
        }
        return !cancel_ && std::fwrite(data, 1, size, file) == size;
    });
    const bool written = std::fclose(file) == 0;

    if (code != 200 || !written || sha256Hex(zip.wstring()) != release.sha256) {
        log_.write("update", "download failed or checksum mismatch, status " + std::to_string(code));
        return false;
    }
    const fs::path staged = work_ / L"staged";
    if (!archive::unpack(zip, staged) || !fs::exists(staged / L"Dropa.exe") ||
        !fs::exists(staged / L"ui" / L"index.html")) {
        log_.write("update", "the package is broken");
        return false;
    }
    return true;
}

bool Updater::apply() {
    if (status().state != UpdateState::Ready || restarting_) return false;
    const fs::path exe = exePath();
    if (!install::swapIn(work_ / L"staged", exe.parent_path(), toUtf8(exe.filename()))) {
        log_.write("update", "cannot replace the files in " + toUtf8(exe.parent_path()));
        set(UpdateState::Failed);
        return false;
    }
    std::wstring command = L"\"" + exe.wstring() + L"\" --after " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        exe.parent_path().c_str(), &startup, &process)) {
        log_.write("update", "cannot start the new version, code " + std::to_string(GetLastError()));
        set(UpdateState::Failed);
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    restarting_ = true;
    return true;
}

void finishUpdate(const wchar_t* commandLine) {
    const std::wstring line = commandLine ? commandLine : L"";
    const std::size_t at = line.find(L"--after ");
    if (at != std::wstring::npos) {
        const DWORD id = static_cast<DWORD>(_wtol(line.c_str() + at + 8));
        if (const HANDLE previous = OpenProcess(SYNCHRONIZE, FALSE, id)) {
            WaitForSingleObject(previous, 30000);
            CloseHandle(previous);
        }
    }
    install::removeOld(exePath().parent_path());
}

}  // namespace dropa::platform
