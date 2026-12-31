// エフェクト: 差す・外す・並べ替える・回す。target はトラックの ID(0 は全体)
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {

void MainViewModel::addEffect(const json& r) {
    if (project_->addEffect(r.at("target").get<int>(), r.at("effect").get<std::string>())) changed();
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

}  // namespace dropa
