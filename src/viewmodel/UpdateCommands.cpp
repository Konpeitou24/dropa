// 自動アップデート: 画面の命令と、状態の知らせ
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {
namespace {

const char* name(UpdateState state) {
    switch (state) {
    case UpdateState::Unsupported: return "unsupported";
    case UpdateState::Store: return "store";
    case UpdateState::Idle: return "idle";
    case UpdateState::Checking: return "checking";
    case UpdateState::Latest: return "latest";
    case UpdateState::Available: return "available";
    case UpdateState::Downloading: return "downloading";
    case UpdateState::Ready: return "ready";
    case UpdateState::Failed: return "failed";
    }
    return "failed";
}

}  // namespace

void MainViewModel::checkUpdate(const std::string& channel) {
    if (!updater_) return;
    updater_->check(channelFrom(channel));
    publishUpdate(true);
}

void MainViewModel::downloadUpdate() {
    if (!updater_) return;
    updater_->download();
    publishUpdate(true);
}

// 保存できた時だけ入れ替える
void MainViewModel::applyUpdate() {
    if (!updater_ || !save()) return;
    updater_->apply();
    publishUpdate(true);
}

void MainViewModel::publishUpdate(bool always) {
    if (!updater_) return;
    const UpdateStatus status = updater_->status();
    if (!always && status == sentUpdate_) return;
    sentUpdate_ = status;
    view_.send(json{{"type", "update"}, {"state", name(status.state)}, {"current", status.current},
                    {"next", status.next}, {"notes", status.notes}, {"percent", status.percent}}.dump());
}

// 裏の作業中と、まだ知らせていない変化がある間は tick を続ける
bool MainViewModel::updating() const {
    if (!updater_) return false;
    const UpdateStatus status = updater_->status();
    return status.state == UpdateState::Checking || status.state == UpdateState::Downloading || !(status == sentUpdate_);
}

}  // namespace dropa
