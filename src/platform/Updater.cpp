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

// 安定版は latest(印付きを含まない)。ほかは一覧から選ぶ
constexpr const char* kLatest = "https://api.github.com/repos/Konpeitou24/dropa/releases/latest";
constexpr const char* kList = "https://api.github.com/repos/Konpeitou24/dropa/releases?per_page=100";
constexpr std::size_t kMaxAnswer = 4 * 1024 * 1024;

fs::path exePath() {
    std::wstring path(32768, L'\0');  // 深い場所でも切れない長さ
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

}  // namespace

Updater::Updater(IErrorLog& log, fs::path workFolder, std::string version, bool store) : log_(log), work_(std::move(workFolder)) {
    status_.current = std::move(version);
    status_.state = store ? UpdateState::Store : status_.current.empty() ? UpdateState::Unsupported : UpdateState::Idle;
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

void Updater::check(Channel channel) {
    {
        std::lock_guard lock(mutex_);
        const UpdateState now = status_.state;
        const bool changed = channel_ != channel;
        channel_ = channel;
        // 作業中なら、終わった時に裏の側が種類の違いに気づいてやり直す
        if (now == UpdateState::Unsupported || now == UpdateState::Store || now == UpdateState::Checking || now == UpdateState::Downloading ||
            ((now == UpdateState::Available || now == UpdateState::Ready) && !changed)) {
            return;
        }
        status_.state = UpdateState::Checking;
        status_.next.clear();
    }
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this] { refresh(); });
}

void Updater::refresh() {
    for (;;) {
        Channel used;
        {
            std::lock_guard lock(mutex_);
            used = channel_;
            status_.state = UpdateState::Checking;
            status_.next.clear();
            release_.reset();
        }
        UpdateState result = UpdateState::Failed;
        try {
            result = run(used);
        } catch (const std::exception& error) {
            log_.write("update", error.what());
        }
        if (cancel_ || finish(result, used)) return;
    }
}

void Updater::download() {
    Release release;
    Channel used;
    {
        std::lock_guard lock(mutex_);
        // 失敗した後は、同じ版をもう一度取りに行ける
        if (!release_ || (status_.state != UpdateState::Available && status_.state != UpdateState::Failed)) return;
        release = *release_;
        used = channel_;
        status_.state = UpdateState::Downloading;
        status_.percent = 0;
    }
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, release, used] {
        bool done = false;
        try {
            done = fetch(release);
        } catch (const std::exception& error) {
            log_.write("update", error.what());
        }
        // 取得中に版の種類が変えられていたら、確認し直す
        if (!cancel_ && !finish(done ? UpdateState::Ready : UpdateState::Failed, used)) refresh();
    });
}

bool Updater::finish(UpdateState state, Channel used) {
    std::lock_guard lock(mutex_);
    if (channel_ != used) return false;
    status_.state = state;
    return true;
}

UpdateState Updater::run(Channel channel) {
    std::string body;
    const int code = httpsGet(channel == Channel::Stable ? kLatest : kList,
                              [&](const char* data, std::size_t size, unsigned long long) {
                                  body.append(data, size);
                                  return !cancel_ && body.size() < kMaxAnswer;
                              });
    if (code == 404) return UpdateState::Latest;  // まだ公開版がない
    std::optional<Release> release;
    if (code == 200) release = channel == Channel::Stable ? parseRelease(body) : pickRelease(body, channel);
    if (!release) {
        if (code == 200 && body.find("\"tag_name\"") == std::string::npos) return UpdateState::Latest;  // 一覧が空
        log_.write("update", "cannot read the releases, status " + std::to_string(code));
        return UpdateState::Failed;
    }
    if (!isNewerVersion(release->version, status().current)) return UpdateState::Latest;
    {
        std::lock_guard lock(mutex_);
        status_.next = release->version;
        status_.notes = release->notes;
        status_.percent = 0;
        release_ = *release;
    }
    return UpdateState::Available;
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
    if (at == std::wstring::npos) return;  // 更新の直後だけ片付ける
    {
        const DWORD id = static_cast<DWORD>(_wtol(line.c_str() + at + 8));
        if (const HANDLE previous = OpenProcess(SYNCHRONIZE, FALSE, id)) {
            WaitForSingleObject(previous, 30000);
            CloseHandle(previous);
        }
    }
    const std::filesystem::path exe = exePath();
    install::removeOld(exe.parent_path(), toUtf8(exe.filename()));
}

}  // namespace dropa::platform
