// インサートの VST3: 読み込み、状態の保存、画面
#include "../core/PathText.h"
#include "MainViewModel.h"

namespace dropa {
namespace {

// 曲の中の、全部のインサート
std::vector<const Effect*> allEffects(const Project& project) {
    std::vector<const Effect*> out;
    const auto add = [&out](const std::vector<Effect>& list) {
        for (const Effect& e : list) out.push_back(&e);
    };
    add(project.inserts);
    for (const SendBus& bus : project.sends) add(bus.inserts);
    for (const Track& track : project.tracks()) add(track.inserts);
    return out;
}

std::string keyOf(const PluginRef& plugin) { return plugin.path + "\n" + plugin.classId; }

}  // namespace

// 曲の指定に合わせて、読み込む・外す
void MainViewModel::syncEffects() {
    std::map<int, Loaded> next;
    if (project_) {
        for (const Effect* effect : allEffects(*project_)) {
            if (!effect->plugin) continue;
            const std::string key = keyOf(*effect->plugin);
            const auto old = effects_.find(effect->id);
            if (old != effects_.end() && old->second.key == key) {
                next[effect->id] = old->second;
                continue;
            }
            // 外して戻した時は、最後の状態で読み直す
            PluginRef wanted = *effect->plugin;
            if (const auto seen = remembered_.find(effectMemory(effect->id, key)); seen != remembered_.end()) {
                wanted.component = seen->second.first;
                wanted.controller = seen->second.second;
            }
            if (dirty_) store_.save(*project_);  // 読み込みで落ちても、直前までの曲は残る
            std::shared_ptr<IInstrument> plugin = plugins_ ? plugins_->load(wanted) : nullptr;
            const bool ok = std::dynamic_pointer_cast<EffectUnit>(plugin) != nullptr;
            if (!ok) {
                log_.write("plugin", "could not load effect " + wanted.path);
                publishError(plugins_ && plugins_->blocked(wanted) ? "pluginBlocked" : "plugin");
                plugin = nullptr;
            }
            next[effect->id] = {key, plugin, ok};
        }
    }
    bool differs = next.size() != effects_.size();
    for (const auto& [id, loaded] : effects_) {
        const auto kept = next.find(id);
        if (kept != next.end() && kept->second.instrument == loaded.instrument) continue;
        differs = true;
        forgetEffect(id, loaded);
    }
    for (const auto& [id, loaded] : next) {
        if (!effects_.count(id)) differs = true;
    }
    effects_ = std::move(next);
    if (!differs) return;
    EffectPlugins units;
    for (const auto& [id, loaded] : effects_) {
        if (auto unit = std::dynamic_pointer_cast<EffectUnit>(loaded.instrument)) units[id] = unit;
    }
    audio_.setEffectPlugins(units);
}

std::string MainViewModel::effectMemory(int id, const std::string& key) {
    return "effect\n" + std::to_string(id) + "\n" + key;
}

// 外す前に、画面を閉じて状態を覚えておく
void MainViewModel::forgetEffect(int id, const Loaded& loaded) {
    if (!loaded.ok || !plugins_) return;
    plugins_->closeEditor(*loaded.instrument);
    const auto state = plugins_->state(*loaded.instrument);
    if (state.first.empty()) return;
    remembered_[effectMemory(id, loaded.key)] = {std::make_shared<const std::string>(state.first),
                                                 std::make_shared<const std::string>(state.second)};
}

void MainViewModel::captureEffects() {
    if (!project_ || !plugins_) return;
    for (const auto& [id, loaded] : effects_) {
        if (!loaded.ok) continue;
        const auto state = plugins_->state(*loaded.instrument);
        if (state.first.empty()) continue;  // 読めなかった時は、前の状態を残す
        if (project_->setEffectState(id, state.first, state.second)) dirty_ = true;
    }
}

// 書き出し用に、今の状態でもう1つずつ読み込む(画面で使っている物には触らない)。読めなければ false
bool MainViewModel::exportEffects(EffectPlugins& out) {
    captureEffects();
    for (const Effect* effect : allEffects(*project_)) {
        if (!effect->plugin || !effect->on) continue;
        auto plugin = plugins_ ? plugins_->load(*effect->plugin) : nullptr;
        if (plugin) plugin->setOffline(true);
        auto unit = std::dynamic_pointer_cast<EffectUnit>(plugin);
        if (!unit) return false;
        out[effect->id] = std::move(unit);
    }
    return true;
}

// {"id"}
void MainViewModel::openEffect(const nlohmann::json& r) {
    const auto found = effects_.find(r.at("id").get<int>());
    if (found == effects_.end() || !found->second.ok || !plugins_) return;
    for (const Effect* effect : allEffects(*project_)) {
        if (effect->id != found->first || !effect->plugin) continue;
        if (!plugins_->openEditor(found->second.instrument, effect->plugin->name)) publishError("pluginScreen");
    }
    audio_.setMix(mixdown(*project_));
    audio_.setMonitoring(true);
}

}  // namespace dropa
