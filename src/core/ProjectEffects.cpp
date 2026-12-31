// Project のうち、インサートとセンド
#include "Project.h"

#include <algorithm>

namespace dropa {

std::vector<Effect>* Project::chain(int target) {
    if (target == 0) return &inserts;
    if (target < 0) {
        SendBus* bus = findSend(-target);
        return bus ? &bus->inserts : nullptr;
    }
    Track* track = findTrack(target);
    return track ? &track->inserts : nullptr;
}

SendBus* Project::findSend(int id) {
    const auto found = std::find_if(sends.begin(), sends.end(), [id](const SendBus& s) { return s.id == id; });
    return found == sends.end() ? nullptr : &*found;
}

int Project::addEffect(int target, const std::string& type) {
    std::vector<Effect>* list = chain(target);
    Effect effect{nextEffect_, type, true, {}};
    if (!list || list->size() >= kMaxInserts || !effectDefaults(type, effect.values)) return 0;
    list->push_back(std::move(effect));
    return nextEffect_++;
}

int Project::addPluginEffect(int target, PluginRef plugin) {
    std::vector<Effect>* list = chain(target);
    if (!list || list->size() >= kMaxInserts || plugin.path.empty() || plugin.classId.empty()) return 0;
    plugin.effect = true;
    list->push_back({nextEffect_, "vst3", true, {}, std::make_shared<const PluginRef>(std::move(plugin))});
    return nextEffect_++;
}

bool Project::setEffectState(int effect, const std::string& component, const std::string& controller) {
    std::vector<std::vector<Effect>*> lists{&inserts};
    for (SendBus& bus : sends) lists.push_back(&bus.inserts);
    for (Track& track : tracks_) lists.push_back(&track.inserts);
    const auto same = [](const std::shared_ptr<const std::string>& a, const std::string& b) {
        return a ? *a == b : b.empty();
    };
    for (std::vector<Effect>* list : lists) {
        for (Effect& e : *list) {
            if (e.id != effect || !e.plugin) continue;
            if (same(e.plugin->component, component) && same(e.plugin->controller, controller)) return false;
            PluginRef next = *e.plugin;  // 取り消し用の写しと中身を分ける
            next.component = std::make_shared<const std::string>(component);
            next.controller = std::make_shared<const std::string>(controller);
            e.plugin = std::make_shared<const PluginRef>(std::move(next));
            return true;
        }
    }
    return false;
}

bool Project::removeEffect(int target, int effect) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    const auto end = std::remove_if(list->begin(), list->end(), [effect](const Effect& e) { return e.id == effect; });
    if (end == list->end()) return false;
    list->erase(end, list->end());
    return true;
}

bool Project::moveEffect(int target, int effect, int to) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    const auto found = std::find_if(list->begin(), list->end(), [effect](const Effect& e) { return e.id == effect; });
    if (found == list->end()) return false;
    const int from = static_cast<int>(found - list->begin());
    to = std::clamp(to, 0, static_cast<int>(list->size()) - 1);
    if (to == from) return false;
    Effect moved = std::move(*found);
    list->erase(found);
    list->insert(list->begin() + to, std::move(moved));
    return true;
}

bool Project::setEffect(int target, int effect, bool on, std::array<double, 4> values) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    for (double& v : values) v = v >= 0.0 ? (std::min)(v, 1.0) : 0.0;
    for (Effect& e : *list) {
        if (e.id != effect) continue;
        if (e.on == on && e.values == values) return false;
        e.on = on;
        e.values = values;
        return true;
    }
    return false;
}

void Project::restoreInserts(int target, std::vector<Effect> effects) {
    std::vector<Effect>* list = chain(target);
    if (!list) return;
    if (effects.size() > kMaxInserts) effects.resize(kMaxInserts);
    for (const Effect& e : effects) nextEffect_ = (std::max)(nextEffect_, e.id + 1);
    *list = std::move(effects);
}

int Project::addSend(const std::string& type) {
    std::array<double, 4> values;
    if (sends.size() >= kMaxSends || (!type.empty() && !effectDefaults(type, values))) return 0;
    const int id = nextSend_++;
    sends.push_back({id, 1.0, {}});
    if (!type.empty()) addEffect(-id, type);
    return id;
}

bool Project::removeSend(int id) {
    const auto end = std::remove_if(sends.begin(), sends.end(), [id](const SendBus& s) { return s.id == id; });
    if (end == sends.end()) return false;
    sends.erase(end, sends.end());
    for (Track& track : tracks_) track.sends.erase(id);
    return true;
}

bool Project::setSendLevel(int id, double level) {
    SendBus* bus = findSend(id);
    level = std::clamp(level, 0.0, kMaxGain);
    if (!bus || bus->level == level) return false;
    bus->level = level;
    return true;
}

bool Project::setSend(int track, int id, double amount) {
    Track* found = findTrack(track);
    if (!found || !findSend(id)) return false;
    amount = amount > 0.0 ? (std::min)(amount, 1.0) : 0.0;
    const auto now = found->sends.find(id);
    if ((now == found->sends.end() ? 0.0 : now->second) == amount) return false;
    if (amount > 0.0) found->sends[id] = amount;
    else found->sends.erase(id);
    return true;
}

void Project::restoreSend(SendBus bus) {
    if (bus.id <= 0 || findSend(bus.id) || sends.size() >= kMaxSends) return;
    nextSend_ = (std::max)(nextSend_, bus.id + 1);
    std::vector<Effect> effects = std::move(bus.inserts);
    bus.inserts.clear();
    bus.level = std::clamp(bus.level, 0.0, kMaxGain);
    const int id = bus.id;
    sends.push_back(std::move(bus));
    restoreInserts(-id, std::move(effects));
}

}  // namespace dropa
