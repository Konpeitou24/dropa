#include "ReaderProcess.h"

#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>

#include "../core/Alive.h"
#include "../core/PathText.h"
#include "PluginHost.h"

namespace fs = std::filesystem;

namespace dropa::platform {
namespace {

constexpr int kFrames = 1024;
constexpr std::size_t kEvents = 1024;
constexpr DWORD kLoadLimit = 60000;  // ミリ秒。超えたら、固まったとみなす
constexpr DWORD kWorkLimit = 10000;

enum class Op : std::uint32_t { load, prepare, state, reset, process, quit };

struct Shared {
    Op op;
    std::uint32_t ok;
    double sampleRate, tempo;
    std::int32_t frames;
    std::uint32_t count;
    NoteEvent events[kEvents];
    float left[kFrames], right[kFrames];
    char path[4096], classId[64];
    wchar_t component[1024], controller[1024];  // 状態を書いたファイル
};

struct Handle {
    HANDLE value = nullptr;
    ~Handle() {
        if (value) CloseHandle(value);
    }
};

std::string readFile(const wchar_t* file) {
    std::ifstream in(fs::path(file), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// 子の側の仕事: 頼まれた順に音源を動かす
void serve(Shared& shared, HANDLE request, HANDLE reply, HANDLE parent) {
    std::shared_ptr<vst3::Instrument> instrument;
    const HANDLE waiting[] = {request, parent};
    for (;;) {
        // 音色の読み込みにメッセージを使う音源があるので、待つ間も回す
        const DWORD woke = MsgWaitForMultipleObjects(2, waiting, FALSE, INFINITE, QS_ALLINPUT);
        if (woke == WAIT_OBJECT_0 + 2) {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            continue;
        }
        if (woke != WAIT_OBJECT_0 || shared.op == Op::quit) return;  // 本体が終わった時も
        const auto restore = [&] { instrument->setState({readFile(shared.component), readFile(shared.controller)}); };
        if (shared.op == Op::load) {
            instrument = openPlugin(shared.path, shared.classId);
            if (instrument) {
                instrument->setOffline(true);
                restore();
            }
        } else if (instrument) {
            if (shared.op == Op::prepare) instrument->prepare(shared.sampleRate, shared.frames);
            else if (shared.op == Op::state) restore();
            else if (shared.op == Op::reset) instrument->reset();
            else {
                const int frames = std::clamp(static_cast<int>(shared.frames), 0, kFrames);
                std::memset(shared.left, 0, sizeof(float) * frames);
                std::memset(shared.right, 0, sizeof(float) * frames);
                instrument->setTempo(shared.tempo);
                instrument->process(shared.events, (std::min<std::size_t>)(shared.count, kEvents), shared.left, shared.right, frames);
            }
        }
        shared.ok = instrument && !instrument->failed();
        SetEvent(reply);
    }
}

std::wstring named(const std::wstring& name, const wchar_t* part) { return name + L"-" + part; }

}  // namespace

bool runReadAheadProcess() {
    int count = 0;
    wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) return false;
    const bool wanted = count == 4 && std::wstring(args[1]) == L"--read-ahead";
    if (wanted) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // 落ちても窓を出さない
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const std::wstring name = args[2];
        const Handle mapping{OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, named(name, L"memory").c_str())};
        const Handle request{OpenEventW(SYNCHRONIZE, FALSE, named(name, L"request").c_str())};
        const Handle reply{OpenEventW(EVENT_MODIFY_STATE, FALSE, named(name, L"reply").c_str())};
        const Handle parent{OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(_wtoi(args[3])))};
        auto* shared = mapping.value ? static_cast<Shared*>(MapViewOfFile(mapping.value, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)))
                                     : nullptr;
        if (shared && request.value && reply.value && parent.value) serve(*shared, request.value, reply.value, parent.value);
    }
    LocalFree(args);
    return wanted;
}

// 親の側から見た、子ひとつ
struct RemoteInstrument::Link {
    Handle mapping, request, reply, process;
    Shared* shared = nullptr;
    std::wstring name;
    std::atomic<bool> dead{true};  // 子を起動できたら false

    ~Link() {
        if (process.value && !dead) {
            shared->op = Op::quit;
            SetEvent(request.value);
            if (WaitForSingleObject(process.value, 2000) != WAIT_OBJECT_0) TerminateProcess(process.value, 1);
        }
        if (shared) UnmapViewOfFile(shared);
    }

    // 返事を待つ。読み込みのように長い頼みは、小刻みに待って画面の応答を続ける(音を作る時は、そのまま待つ)
    static DWORD wait(const HANDLE (&waiting)[2], Op op, DWORD limit) {
        if (op == Op::process) return WaitForMultipleObjects(2, waiting, FALSE, limit);
        const ULONGLONG until = GetTickCount64() + limit;
        DWORD woke = WAIT_TIMEOUT;
        while (woke == WAIT_TIMEOUT && GetTickCount64() < until) {
            alive();
            woke = WaitForMultipleObjects(2, waiting, FALSE, 100);
        }
        return woke;
    }

    // 詰めた頼みを送って返事を待つ
    bool call(Op op, DWORD limit) {
        if (dead) return false;
        shared->op = op;
        shared->ok = 0;
        SetEvent(request.value);
        const HANDLE waiting[] = {reply.value, process.value};
        if (wait(waiting, op, limit) == WAIT_OBJECT_0 && shared->ok) return true;
        dead = true;  // 落ちたか固まった
        TerminateProcess(process.value, 1);
        return false;
    }

    // 状態を一時ファイルに書いて、その場所を渡す
    void put(const std::string& component, const std::string& controller, const fs::path& folder) {
        const auto write = [&](const std::string& bytes, const wchar_t* part, wchar_t (&out)[1024]) {
            const fs::path file = folder / (name.substr(name.find(L'\\') + 1) + L"-" + part);
            std::ofstream(file, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            wcsncpy_s(out, file.c_str(), _TRUNCATE);
        };
        write(component, L"component", shared->component);
        write(controller, L"controller", shared->controller);
    }

    void tidy() {
        std::error_code error;
        if (!shared) return;
        fs::remove(shared->component, error);
        fs::remove(shared->controller, error);
    }
};

RemoteInstrument::RemoteInstrument(PluginRef plugin, fs::path folder, IErrorLog& log)
    : plugin_(std::move(plugin)), folder_(std::move(folder)), log_(log) {}

RemoteInstrument::~RemoteInstrument() = default;

std::shared_ptr<RemoteInstrument> RemoteInstrument::start(const PluginRef& plugin, const fs::path& folder, IErrorLog& log) {
    std::shared_ptr<RemoteInstrument> instrument(new RemoteInstrument(plugin, folder, log));
    return instrument->launch() ? instrument : nullptr;
}

bool RemoteInstrument::launch() {
    static std::atomic<unsigned> serial{0};
    link_ = std::make_unique<Link>();
    Link& link = *link_;
    link.name = L"Local\\DropaReader-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++serial);
    link.mapping.value = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared),
                                            named(link.name, L"memory").c_str());
    link.request.value = CreateEventW(nullptr, FALSE, FALSE, named(link.name, L"request").c_str());
    link.reply.value = CreateEventW(nullptr, FALSE, FALSE, named(link.name, L"reply").c_str());
    if (link.mapping.value) link.shared = static_cast<Shared*>(MapViewOfFile(link.mapping.value, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
    if (!link.shared || !link.request.value || !link.reply.value) return false;

    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr, exe, 32768);
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --read-ahead " + link.name + L" " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    link.process.value = process.hProcess;
    link.dead = false;

    strncpy_s(link.shared->path, plugin_.path.c_str(), _TRUNCATE);
    strncpy_s(link.shared->classId, plugin_.classId.c_str(), _TRUNCATE);
    link.put(plugin_.component ? *plugin_.component : "", plugin_.controller ? *plugin_.controller : "", folder_);
    const bool loaded = link.call(Op::load, kLoadLimit);
    link.tidy();
    return loaded;
}

bool RemoteInstrument::broken() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return link_->dead;
}

void RemoteInstrument::sendPrepare() {
    if (link_->dead || sampleRate_ <= 0) return;
    link_->shared->sampleRate = sampleRate_;
    link_->shared->frames = maxFrames_;
    link_->call(Op::prepare, kLoadLimit);
}

void RemoteInstrument::prepare(double sampleRate, int maxFrames) {
    std::lock_guard<std::mutex> lock(mutex_);
    maxFrames = (std::min)(maxFrames, kFrames);
    if (sampleRate == sampleRate_ && maxFrames == maxFrames_) return;
    sampleRate_ = sampleRate;
    maxFrames_ = maxFrames;
    sendPrepare();
}

void RemoteInstrument::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (link_->dead) {
        log_.write("plugin", "read-ahead process restarted: " + plugin_.path);
        if (!launch()) return;
        sendPrepare();
    }
    link_->call(Op::reset, kWorkLimit);
}

void RemoteInstrument::setTempo(double bpm) {
    std::lock_guard<std::mutex> lock(mutex_);
    tempo_ = bpm;
}

void RemoteInstrument::process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (link_->dead || frames <= 0 || frames > maxFrames_) return;
    Shared& shared = *link_->shared;
    shared.count = static_cast<std::uint32_t>((std::min)(count, kEvents));
    std::copy(events, events + shared.count, shared.events);
    shared.frames = frames;
    shared.tempo = tempo_;
    if (!link_->call(Op::process, kWorkLimit)) return;
    for (int i = 0; i < frames; ++i) {
        left[i] += shared.left[i];
        right[i] += shared.right[i];
    }
}

void RemoteInstrument::setState(const std::string& component, const std::string& controller) {
    std::lock_guard<std::mutex> lock(mutex_);
    // 起動し直す時のために覚えておく
    plugin_.component = std::make_shared<const std::string>(component);
    plugin_.controller = std::make_shared<const std::string>(controller);
    if (link_->dead) return;
    link_->put(component, controller, folder_);
    link_->call(Op::state, kLoadLimit);
    link_->tidy();
}

}  // namespace dropa::platform
