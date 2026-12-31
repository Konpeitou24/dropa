// Player のうち、エフェクトの受け渡しと処理。作るのは画面側、鳴らすのは音声スレッド
#include "Player.h"

namespace dropa {

// mutex_ を取ってから。差した内容を、音声スレッドが使う形にする
std::vector<Player::Slot> Player::rack(const std::vector<Effect>& effects) {
    std::vector<Slot> slots;
    for (const Effect& effect : effects) {
        auto& unit = units_[{effect.id, effect.type}];  // 値を変えても、余韻が切れないように使い回す
        if (!unit) unit = makeEffect(effect.type, sampleRate_);
        if (unit && effect.on) slots.push_back({unit.get(), effect.values});
    }
    return slots;
}

// mutex_ を取ってから
void Player::setRacks(const Mix& mix) {
    for (auto& [id, t] : registry_) {
        t->pendingRack.clear();
        t->rackChanged = true;
    }
    for (const ChannelGain& channel : mix.channels) {
        if (channel.inserts.empty()) continue;
        Lane& t = lane(channel.track);
        t.pendingRack = rack(channel.inserts);
        t.rackChanged = true;
    }
    pendingMasterRack_ = rack(mix.inserts);
    masterRackChanged_ = true;
}

void Player::runRack(const std::vector<Slot>& slots, float* left, float* right, int frames) noexcept {
    for (const Slot& slot : slots) slot.unit->process(slot.values, metronome_.bpm(), left, right, frames);
}

}  // namespace dropa
