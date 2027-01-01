// エフェクト: 差す・外す・並べ替える・回す。target はトラックの ID(0 は全体)
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {

// {"target", "effect": "gain"(同梱) か "vst3"(path, classId, name)}
void MainViewModel::addEffect(const json& r) {
    const int target = r.at("target").get<int>();
    PluginRef plugin;
    if (r.at("effect").get<std::string>() == "gain") {
        plugin = gainPlugin();
    } else {
        plugin.path = r.at("path").get<std::string>();
        plugin.classId = r.at("classId").get<std::string>();
        plugin.name = r.value("name", "");
    }
    if (plugins_) plugins_->unblock(plugin.path);
    if (project_->addPluginEffect(target, std::move(plugin))) changed();
}

void MainViewModel::removeEffect(const json& r) {
    if (project_->removeEffect(r.at("target").get<int>(), r.at("id").get<int>())) changed();
}

void MainViewModel::moveEffect(const json& r) {
    if (project_->moveEffect(r.at("target").get<int>(), r.at("id").get<int>(), r.at("to").get<int>())) changed();
}

// {"target", "id", "on"}
void MainViewModel::setEffect(const json& r) {
    if (project_->setEffect(r.at("target").get<int>(), r.at("id").get<int>(), r.at("on").get<bool>())) changed();
}

// {"track": そこから送り始めるトラック}
void MainViewModel::addSend(const json& r) {
    const int id = project_->addSend();
    if (!id) return;
    project_->setSend(r.value("track", 0), id, 0.3);
    changed();
}

void MainViewModel::removeSend(const json& r) {
    if (project_->removeSend(r.at("id").get<int>())) changed();
}

// 量と戻りの大きさ。回している途中の扱いは setEffect と同じ
void MainViewModel::setSend(const json& r) {
    const bool moved = r.contains("amount") ? project_->setSend(r.at("track").get<int>(), r.at("id").get<int>(), r.at("amount").get<double>())
                                            : project_->setSendLevel(r.at("id").get<int>(), r.at("level").get<double>());
    const bool commit = r.value("commit", true);
    live_ = live_ || (moved && !commit);
    if (commit && !moved && !live_) return;
    mixChanged(commit);
}

}  // namespace dropa
