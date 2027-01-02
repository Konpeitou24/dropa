#include "PluginHost.h"

#include <shellapi.h>

#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "../core/Alive.h"
#include "../core/PathText.h"
#include "../core/PluginCatalog.h"
#include "ReaderProcess.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa::platform {
namespace {

constexpr DWORD kScanLimit = 30000;  // ミリ秒。これを超えて返事が無ければ打ち切る

// 読み込んだ部品。最後の持ち手が無くなったら放す
class Module {
public:
    static std::shared_ptr<Module> load(const std::string& path) {
        static std::map<std::string, std::weak_ptr<Module>> open;  // 画面側のスレッドだけが使う
        if (auto held = open[path].lock()) return held;
        fs::path file = fromUtf8(path);
        std::error_code error;
        if (fs::is_directory(file, error)) file = file / L"Contents" / L"x86_64-win" / file.filename();
        std::shared_ptr<Module> module(new Module);
        module->library_ = LoadLibraryExW(file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module->library_) return nullptr;
        if (const auto start = reinterpret_cast<bool (*)()>(GetProcAddress(module->library_, "InitDll"))) {
            if (!start()) return nullptr;
        }
        const auto get = reinterpret_cast<Steinberg::IPluginFactory*(PLUGIN_API*)()>(
            GetProcAddress(module->library_, "GetPluginFactory"));
        module->factory_ = get ? get() : nullptr;
        if (!module->factory_) return nullptr;
        open[path] = module;
        return module;
    }
    ~Module() {
        if (factory_) factory_->release();
        if (!library_) return;
        if (const auto stop = reinterpret_cast<bool (*)()>(GetProcAddress(library_, "ExitDll"))) stop();
        FreeLibrary(library_);
    }
    Steinberg::IPluginFactory& factory() { return *factory_; }

private:
    Module() = default;
    HMODULE library_ = nullptr;
    Steinberg::IPluginFactory* factory_ = nullptr;
};

long long stampOf(const std::string& path) {
    std::error_code error;
    const auto time = fs::last_write_time(fromUtf8(path), error);
    return error ? 0 : static_cast<long long>(time.time_since_epoch().count());
}

// 音源の分類(VST3 の言い方)を、画面のツリーの分類へ
std::string categoryOf(const std::string& sub) {
    const auto has = [&sub](const char* word) { return sub.find(word) != std::string::npos; };
    if (has("Drum")) return "drums";
    if (has("Piano") || has("Keyboard") || has("Organ")) return "keyboard";
    if (has("Guitar")) return "guitar";
    if (has("Bass")) return "bass";
    if (has("Synth")) return "synth";
    return "other";
}

std::string readText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

}  // namespace

std::shared_ptr<vst3::Instrument> openPlugin(const std::string& path, const std::string& classId, bool effect) {
    try {
        if (auto module = Module::load(path)) return vst3::Instrument::create(module->factory(), classId, module, effect);
    } catch (...) {
    }
    return nullptr;
}

bool runPluginScanProcess() {
    int count = 0;
    wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) return false;
    const bool wanted = count == 4 && std::wstring(args[1]) == L"--scan-plugin";
    if (wanted) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // 落ちても窓を出さない
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const std::string path = toUtf8(fs::path(args[3]));
        json parts = json::array();
        if (auto module = Module::load(path)) {
            for (const vst3::ClassEntry& entry : vst3::listClasses(module->factory())) {
                parts.push_back({{"id", entry.id}, {"name", entry.name}, {"vendor", entry.vendor},
                                 {"instrument", entry.instrument}, {"category", entry.instrument ? categoryOf(entry.categories) : entry.categories}});
            }
        }
        std::ofstream(fs::path(args[2]), std::ios::binary) << parts.dump(-1, ' ', false, json::error_handler_t::replace);
    }
    LocalFree(args);
    return wanted;
}

PluginHost::PluginHost(IErrorLog& log, fs::path folder, HWND owner, fs::path bundled)
    : log_(log), folder_(std::move(folder)), owner_(owner) {
    bundled_ = std::move(bundled);
    std::error_code error;
    fs::create_directories(folder_, error);
    const json saved = json::parse(readText(folder_ / L"plugins.json"), nullptr, false);
    if (saved.is_object()) {
        try {
            for (const auto& [path, item] : saved.items()) {
                Known known{item.at("stamp").get<long long>(), {}};
                for (const json& p : item.at("parts")) {
                    known.parts.push_back({path, p.at("id"), p.at("name"), p.at("vendor"), p.at("category"), p.at("instrument")});
                }
                // 前の版はエフェクトの分類も「other」にしていた。それは調べ直す
                if (std::none_of(known.parts.begin(), known.parts.end(),
                                 [](const FoundPlugin& p) { return !p.instrument && p.category == "other"; })) {
                    known_[path] = std::move(known);
                }
            }
        } catch (const json::exception&) {
            known_.clear();  // 壊れていたら調べ直す
        }
    }
    std::istringstream blocked(readText(folder_ / L"blocked.txt"));
    for (std::string line; std::getline(blocked, line);) blocked_.insert(line);
    // 前回、読み込みの途中で落ちた物は、もう自動では読まない
    if (const std::string crashed = readText(folder_ / L"loading.txt"); !crashed.empty()) {
        blocked_.insert(crashed);
        std::ofstream(folder_ / L"blocked.txt", std::ios::binary | std::ios::app) << crashed << '\n';
        log_.write("plugin", "disabled after a crash: " + crashed);
        fs::remove(folder_ / L"loading.txt", error);
    }
}

PluginHost::~PluginHost() {
    quit_ = true;
    if (thread_.joinable()) thread_.join();
    editors_.clear();
}

bool PluginHost::blocked(const PluginRef& plugin) const {
    return blocked_.count(plugin.path + "|" + std::to_string(stampOf(plugin.path))) != 0;
}

void PluginHost::unblock(const std::string& path) {
    bool removed = false;
    for (auto it = blocked_.begin(); it != blocked_.end();) {
        if (it->rfind(path + "|", 0) == 0) {
            it = blocked_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (!removed) return;
    std::ofstream out(folder_ / L"blocked.txt", std::ios::binary | std::ios::trunc);
    for (const std::string& mark : blocked_) out << mark << '\n';
}

PluginRef PluginHost::located(const PluginRef& plugin) const {
    PluginRef found = plugin;
    found.path = toUtf8(locatePlugin(fromUtf8(plugin.path), bundled_));
    return found;
}

std::shared_ptr<IInstrument> PluginHost::load(const PluginRef& saved) {
    alive();  // 音源が何本もある曲でも、1本ごとに応答する
    const PluginRef plugin = located(saved);
    const std::string mark = plugin.path + "|" + std::to_string(stampOf(plugin.path));
    if (blocked_.count(mark)) return nullptr;
    std::ofstream(folder_ / L"loading.txt", std::ios::binary) << mark;
    std::shared_ptr<vst3::Instrument> instrument = openPlugin(plugin.path, plugin.classId, plugin.effect);
    try {
        if (instrument) {
            instrument->setState({plugin.component ? *plugin.component : "", plugin.controller ? *plugin.controller : ""});
            instrument->setOnEdit([this] { if (edited_) edited_(); });
        }
    } catch (...) {
        instrument = nullptr;
    }
    std::error_code error;
    fs::remove(folder_ / L"loading.txt", error);
    alive();
    return instrument;
}

std::shared_ptr<IInstrument> PluginHost::loadReader(const PluginRef& saved) {
    const PluginRef plugin = located(saved);
    if (auto remote = RemoteInstrument::start(plugin, folder_, log_)) return remote;
    log_.write("plugin", "read-ahead runs inside Dropa: " + plugin.path);
    return load(saved);
}

bool PluginHost::isolated(const IInstrument& instrument) const {
    return dynamic_cast<const RemoteInstrument*>(&instrument) != nullptr;
}

std::pair<std::string, std::string> PluginHost::state(IInstrument& instrument) {
    auto* plugin = dynamic_cast<vst3::Instrument*>(&instrument);
    if (!plugin) return {};
    const vst3::State state = plugin->state();
    return {state.component, state.controller};
}

void PluginHost::restore(IInstrument& instrument, const std::string& component, const std::string& controller) {
    if (auto* plugin = dynamic_cast<vst3::Instrument*>(&instrument)) plugin->setState({component, controller});
    if (auto* remote = dynamic_cast<RemoteInstrument*>(&instrument)) remote->setState(component, controller);
}

bool PluginHost::openEditor(const std::shared_ptr<IInstrument>& instrument, const std::string& title) {
    editors_.erase(std::remove_if(editors_.begin(), editors_.end(), [](const auto& e) { return !e->isOpen(); }),
                   editors_.end());
    for (const auto& editor : editors_) {
        if (editor->shows(*instrument)) {
            editor->raise();
            return true;
        }
    }
    auto plugin = std::dynamic_pointer_cast<vst3::Instrument>(instrument);
    if (!plugin) return false;
    auto editor = PluginEditor::open(owner_, std::move(plugin), title, [this] { if (edited_) edited_(); });
    if (!editor) {
        log_.write("plugin", "no editor: " + title);
        return false;
    }
    editors_.push_back(std::move(editor));
    return true;
}

void PluginHost::closeEditor(IInstrument& instrument) {
    editors_.erase(std::remove_if(editors_.begin(), editors_.end(),
                                  [&instrument](const auto& e) { return !e->isOpen() || e->shows(instrument); }),
                   editors_.end());
}

void PluginHost::scan(const std::vector<std::string>& paths) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        listed_ = paths;
        queue_.clear();
        for (const std::string& path : paths) {
            const auto known = known_.find(path);
            if (known == known_.end() || known->second.stamp != stampOf(path)) queue_.push_back(path);
        }
        if (queue_.empty() || working_) return;
    }
    if (thread_.joinable()) thread_.join();
    working_ = true;
    thread_ = std::thread([this] { work(); });
}

std::vector<FoundPlugin> PluginHost::found() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<FoundPlugin> out;
    for (const std::string& path : listed_) {
        if (const auto known = known_.find(path); known != known_.end()) {
            out.insert(out.end(), known->second.parts.begin(), known->second.parts.end());
        }
    }
    return out;
}

void PluginHost::learn(const std::string& path, Known known) {
    std::lock_guard<std::mutex> lock(mutex_);
    known_[path] = std::move(known);
    fresh_ = true;
}

// 何個か同時に調べる。1個終わるごとに覚えるので、途中で閉じても続きからになる
void PluginHost::work() {
    const int count = static_cast<int>((std::min)(8u, (std::max)(2u, std::thread::hardware_concurrency())));
    for (;;) {
        std::vector<std::string> failed;
        std::mutex saving;  // failed と plugins.json
        const auto take = [this](std::string& path) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (quit_ || queue_.empty()) return false;
            path = queue_.front();
            queue_.erase(queue_.begin());
            return true;
        };
        std::vector<std::thread> workers;
        for (int slot = 0; slot < count; ++slot) {
            workers.emplace_back([&, slot] {
                for (std::string path; take(path);) {
                    Known known{stampOf(path), {}};
                    const bool ok = examine(path, slot, known.parts);
                    std::lock_guard<std::mutex> lock(saving);
                    if (!ok) {
                        failed.push_back(path);
                        continue;
                    }
                    learn(path, std::move(known));
                    remember();
                }
            });
        }
        for (std::thread& worker : workers) worker.join();
        // 同時に読むと失敗する物があるので、最後に1個ずつやり直す
        for (const std::string& path : failed) {
            if (quit_) break;
            Known known{stampOf(path), {}};
            if (!examine(path, 0, known.parts)) log_.write("plugin", "scan failed: " + path);
            if (quit_) break;
            learn(path, std::move(known));  // 失敗した物も覚えて、更新されるまで調べ直さない
            remember();
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (!quit_ && !queue_.empty()) continue;
        working_ = false;
        return;
    }
}

bool PluginHost::examine(const std::string& path, int slot, std::vector<FoundPlugin>& parts) {
    wchar_t self[32768];
    if (!GetModuleFileNameW(nullptr, self, 32768)) return false;
    const fs::path out = folder_ / (L"scan" + std::to_wstring(slot) + L".json");
    std::error_code error;
    fs::remove(out, error);
    std::wstring command = L"\"" + std::wstring(self) + L"\" --scan-plugin \"" + out.wstring() + L"\" \"" +
                           fromUtf8(path).wstring() + L"\"";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        return false;
    }
    DWORD waited = 0;
    while (WaitForSingleObject(process.hProcess, 100) == WAIT_TIMEOUT) {
        waited += 100;
        if (waited >= kScanLimit || quit_) {
            TerminateProcess(process.hProcess, 1);
            break;
        }
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    const json found = json::parse(readText(out), nullptr, false);
    fs::remove(out, error);
    if (!found.is_array()) return false;
    try {
        for (const json& p : found) {
            parts.push_back({path, p.at("id"), p.at("name"), p.at("vendor"), p.at("category"), p.at("instrument")});
        }
    } catch (const json::exception&) {
        return false;
    }
    return true;
}

void PluginHost::remember() {
    json saved = json::object();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [path, known] : known_) {
            json parts = json::array();
            for (const FoundPlugin& p : known.parts) {
                parts.push_back({{"id", p.classId}, {"name", p.name}, {"vendor", p.vendor}, {"category", p.category},
                                 {"instrument", p.instrument}});
            }
            saved[path] = {{"stamp", known.stamp}, {"parts", parts}};
        }
    }
    std::ofstream(folder_ / L"plugins.json", std::ios::binary) << saved.dump(-1, ' ', false, json::error_handler_t::replace);
}

}  // namespace dropa::platform
