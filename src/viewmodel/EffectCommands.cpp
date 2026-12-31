// エフェクト: 差す・外す・並べ替える・回す。target はトラックの ID(0 は全体)
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {

void MainViewModel::addEffect(const json& r) {
    const int target = r.at("target").get<int>();
    const std::string type = r.at("effect").get<std::string>();
    if (type != "vst3") {
        if (project_->addEffect(target, type)) changed();
        return;
    }
    PluginRef plugin;
    plugin.path = r.at("path").get<std::string>();
    plugin.classId = r.at("classId").get<std::string>();
    plugin.name = r.value("name", "");
    if (plugins_) plugins_->unblock(plugin.path);
    if (project_->addPluginEffect(target, std::move(plugin))) changed();
}

void MainViewModel::removeEffect(const json& r) {
    if (project_->removeEffect(r.at("target").get<int>(), r.at("id").get<int>())) changed();
}

void MainViewModel::moveEffect(const json& r) {
    if (project_->moveEffect(r.at("target").get<int>(), r.at("id").get<int>(), r.at("to").get<int>())) changed();
}

// {"target", "id", "on", "values": [4つ], "commit"}。回している途中は音だけ追い、離した時に確定する
void MainViewModel::setEffect(const json& r) {
    const bool changedNow = project_->setEffect(r.at("target").get<int>(), r.at("id").get<int>(), r.at("on").get<bool>(),
                                                r.at("values").get<std::array<double, 4>>());
    const bool commit = r.value("commit", true);
    live_ = live_ || (changedNow && !commit);
    if (commit && !changedNow && !live_) return;
    mixChanged(commit);
}

// {"effect": 最初に差す種類(空なら何も差さない), "track": そこから送り始めるトラック}
void MainViewModel::addSend(const json& r) {
    const int id = project_->addSend(r.at("effect").get<std::string>());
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
