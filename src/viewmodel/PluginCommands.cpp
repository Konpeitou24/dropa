// VST3 の音源: 一覧、トラックへの読み込み、状態の保存、画面
#include <chrono>
#include <filesystem>

#include "../core/PathText.h"
#include "../core/PluginCatalog.h"
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {
namespace {
// 音源が音色を読み終えるのを待つ見込み(ミリ秒)。読み終わりを知らせる仕組みは VST3 に無い
long long settledAt() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count() + 2500;
}
}  // namespace

void MainViewModel::setPluginHost(IPluginHost& host) {
    plugins_ = &host;
    host.setOnEdit([this] { pluginEdited(); });
}

// 標準の場所と、画面で足した場所を調べる
void MainViewModel::publishPlugins(const json& r) {
    std::vector<std::filesystem::path> folders = pluginFolders_;
    for (const json& folder : r.at("folders")) folders.push_back(fromUtf8(folder.get<std::string>()));
    const PluginScan scan = scanPlugins(folders);
    json plugins = json::array(), standard = json::array(), missing = json::array();
    std::vector<std::string> paths;
    for (const PluginFile& plugin : scan.plugins) {
        paths.push_back(toUtf8(plugin.path));
        plugins.push_back({{"name", toUtf8(plugin.path.stem())}, {"path", toUtf8(plugin.path)}});
    }
    for (const auto& folder : pluginFolders_) standard.push_back(toUtf8(folder));
    for (const auto& folder : scan.missing) missing.push_back(toUtf8(folder));
    pluginList_ = json{{"type", "plugins"}, {"plugins", plugins}, {"standard", standard}, {"missing", missing}};
    if (plugins_) plugins_->scan(paths);
    sendPluginList();
}

void MainViewModel::sendPluginList() {
    if (pluginList_.is_null()) return;
    json message = pluginList_;
    json instruments = json::array(), effects = json::array();
    if (plugins_) {
        for (const FoundPlugin& p : plugins_->found()) {
            (p.instrument ? instruments : effects).push_back({{"path", p.path}, {"classId", p.classId}, {"name", p.name}, {"vendor", p.vendor},
                                   {"category", p.category}});
        }
    }
    message["instruments"] = std::move(instruments);
    message["effects"] = std::move(effects);
    message["scanning"] = plugins_ && plugins_->scanning();
    view_.send(message.dump(-1, ' ', false, json::error_handler_t::replace));
}

// 曲の指定に合わせて、読み込む・外す。音の側には、変わった時だけ渡す
void MainViewModel::syncPlugins() {
    syncEffects();
    std::map<int, Loaded> next;
    if (project_) {
        for (const Track& track : project_->tracks()) {
            if (!track.plugin) continue;
            const PluginRef& ref = *track.plugin;
            const std::string key = ref.path + "\n" + ref.classId;
            const auto old = loaded_.find(track.id);
            if (old != loaded_.end() && old->second.key == key) {
                next[track.id] = old->second;
                continue;
            }
            // 同じ音源を外して戻した時は、最後の状態で読み直す
            PluginRef wanted = ref;
            if (const auto seen = remembered_.find(std::to_string(track.id) + "\n" + key); seen != remembered_.end()) {
                wanted.component = seen->second.first;
                wanted.controller = seen->second.second;
                project_->setPluginState(track.id, wanted.component ? *wanted.component : "",
                                         wanted.controller ? *wanted.controller : "");
            }
            if (dirty_) store_.save(*project_);  // 読み込みで落ちても、直前までの曲は残る
            std::shared_ptr<IInstrument> instrument = plugins_ ? plugins_->load(wanted) : nullptr;
            const bool ok = instrument != nullptr;
            if (!ok) {
                log_.write("plugin", "could not load " + ref.path);
                publishError(plugins_ && plugins_->blocked(wanted) ? "pluginBlocked" : "plugin");
                instrument = std::make_shared<SilentInstrument>();
            }
            std::shared_ptr<IInstrument> reader = ok ? plugins_->loadReader(wanted) : nullptr;
            if (reader) reader->setOffline(true);
            else if (ok) log_.write("plugin", "no read-ahead for " + ref.path);
            next[track.id] = {key, instrument, ok, reader, reader ? stampOf(*instrument) : 0, reader ? settledAt() : 0};
        }
    }
    for (const auto& [id, loaded] : loaded_) {
        const auto kept = next.find(id);
        if (kept != next.end() && kept->second.instrument == loaded.instrument) continue;
        forgetPlugin(id, loaded);
    }
    bool differs = next.size() != loaded_.size();
    for (const auto& [id, loaded] : next) {
        const auto old = loaded_.find(id);
        if (old == loaded_.end() || old->second.instrument != loaded.instrument) differs = true;
    }
    loaded_ = std::move(next);
    Instruments instruments;
    for (const auto& [id, loaded] : loaded_) {
        loaded.instrument->setTempo(project_->bpm);
        if (loaded.reader) loaded.reader->setTempo(project_->bpm);
        instruments[id] = loaded.instrument;
    }
    if (!differs) return;
    audio_.setInstruments(instruments);
    audio_.setReaders(readers());
}

std::uint64_t MainViewModel::stampOf(IInstrument& instrument) const {
    const auto state = plugins_->state(instrument);
    const std::hash<std::string> hash;
    return static_cast<std::uint64_t>(hash(state.first)) * 1099511628211ull ^ hash(state.second);
}

Readers MainViewModel::readers() const {
    Readers out;
    for (const auto& [id, loaded] : loaded_) {
        if (loaded.reader) out[id] = {loaded.reader, loaded.stamp, loaded.readyAt,
                                          plugins_->isolated(*loaded.reader) ? std::string() : loaded.key};
    }
    return out;
}

bool MainViewModel::refreshReaders() {
    bool changed = false;
    for (auto& [id, loaded] : loaded_) {
        if (!loaded.reader || !loaded.touched) continue;
        const std::uint64_t stamp = stampOf(*loaded.instrument);
        if (stamp == loaded.stamp) continue;
        if (!changed) audio_.pauseReading();  // 裏で使っている音源は、手を止めてから触る
        const auto state = plugins_->state(*loaded.instrument);
        plugins_->restore(*loaded.reader, state.first, state.second);
        loaded.stamp = stamp;
        loaded.readyAt = settledAt();
        log_.write("plugin", "settings copied to read-ahead: " + loaded.key.substr(0, loaded.key.find('\n')));
        changed = true;
    }
    if (changed) audio_.setReaders(readers());
    return changed;
}

// 外す前に、画面を閉じて状態を覚えておく
void MainViewModel::forgetPlugin(int id, const Loaded& loaded) {
    if (!loaded.ok || !plugins_) return;
    plugins_->closeEditor(*loaded.instrument);
    const auto state = plugins_->state(*loaded.instrument);
    if (state.first.empty()) return;
    remembered_[std::to_string(id) + "\n" + loaded.key] = {std::make_shared<const std::string>(state.first),
                                                           std::make_shared<const std::string>(state.second)};
}

void MainViewModel::capturePlugins() {
    captureEffects();
    if (!project_ || !plugins_) return;
    for (const auto& [id, loaded] : loaded_) {
        if (!loaded.ok) continue;
        const auto state = plugins_->state(*loaded.instrument);
        if (state.first.empty()) continue;  // 読めなかった時は、前の状態を残す
        if (project_->setPluginState(id, state.first, state.second)) dirty_ = true;
    }
}

void MainViewModel::pluginEdited() {
    if (!project_) return;
    for (auto& [id, loaded] : loaded_) loaded.touched = true;  // どの音源かは分からないので、全部を見比べる
    const bool was = dirty_;
    dirty_ = true;
    autoSaver_.schedule();
    if (!was) publishState();
}

void MainViewModel::setPlugin(const json& r) {
    PluginRef plugin;
    plugin.path = r.at("path").get<std::string>();
    plugin.classId = r.at("classId").get<std::string>();
    plugin.name = r.value("name", "");
    const int id = r.at("id").get<int>();
    // 選び直した時は、止めていた音源や読めなかった音源をもう一度読む
    if (plugins_) plugins_->unblock(plugin.path);
    const auto before = loaded_.find(id);
    const bool retry = before != loaded_.end() && !before->second.ok;
    if (retry) loaded_.erase(before);
    if (project_->setPlugin(id, std::move(plugin)) || retry) changed();
}

void MainViewModel::openPlugin(const json& r) {
    const auto found = loaded_.find(r.at("id").get<int>());
    if (found == loaded_.end() || !found->second.ok || !plugins_) return;
    found->second.touched = true;  // 音色の切り替えは、知らせが来ないことがある
    for (const Track& track : project_->tracks()) {
        if (track.id != found->first || !track.plugin) continue;
        if (!plugins_->openEditor(found->second.instrument, track.plugin->name)) publishError("pluginScreen");
    }
    audio_.setMix(mixdown(*project_));
    audio_.setMonitoring(true);  // 音源の画面の鍵盤でも音が出るように
}

}  // namespace dropa
