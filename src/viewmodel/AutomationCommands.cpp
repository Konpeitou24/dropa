// オートメーショントラックと出力先の命令
#include "../core/Schedule.h"
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {

void MainViewModel::setAutomationTrack(const json& r) {
    if (project_->setAutomation(r.at("id").get<int>())) changed();
}

// 点を引いている途中は音だけ追い、離した時に確定する
void MainViewModel::setAutomation(const json& r) {
    std::vector<AutoPoint> points;
    for (const json& p : r.at("points")) points.push_back({p.at(0).get<double>(), p.at(1).get<double>()});
    const bool moved = project_->setPoints(r.at("id").get<int>(), std::move(points));
    if (moved) audio_.setMix(mixdown(*project_));
    tuned(moved, r.value("commit", true));
}

void MainViewModel::setOutput(const json& r) {
    if (project_->setOutput(r.at("id").get<int>(), r.at("target").get<int>())) changed();
}

}  // namespace dropa
