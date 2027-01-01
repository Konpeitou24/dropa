// Player のうち、エフェクトの受け渡しと処理。作るのは画面側、鳴らすのは音声スレッド
#include "Player.h"

namespace dropa {

// mutex_ を取ってから。差した内容を、音声スレッドが使う形にする
Player::Rack Player::rack(const std::vector<Effect>& effects) const {
    Rack units;
    for (const Effect& effect : effects) {
        const auto plugin = plugins_.find(effect.id);  // 読み込めていない物は、素通し
        if (effect.on && plugin != plugins_.end()) units.push_back(plugin->second);
    }
    return units;
}

// mutex_ を取ってから
void Player::setRacks(const Mix& mix) {
    if (&mix != &rackMix_) rackMix_ = mix;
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
    for (std::size_t n = 0; n < kMaxSends; ++n) {
        Return& back = pendingReturns_[n];
        back.rack = n < mix.sends.size() ? rack(mix.sends[n].inserts) : Rack{};
        // 効くエフェクトが無い送り先は返さない(元の音が二重にならないように)
        back.level = back.rack.empty() ? 0.0f : static_cast<float>(mix.sends[n].level);
    }
    masterRackChanged_ = true;
}

void Player::setEffectPlugins(const EffectPlugins& plugins) {
    for (const auto& [id, plugin] : plugins) {
        const auto old = plugins_.find(id);
        if (old == plugins_.end() || old->second != plugin) plugin->prepare(sampleRate_);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    plugins_ = plugins;
    setRacks(rackMix_);
}

void Player::runRack(const Rack& units, float* left, float* right, int frames) noexcept {
    for (const auto& unit : units) unit->process(metronome_.bpm(), left, right, frames);
}

void Player::runSends(float* left, float* right, int frames) noexcept {
    for (std::size_t n = 0; n < kMaxSends; ++n) {
        float* l = sendBuffer_[n * 2].data();
        float* r = sendBuffer_[n * 2 + 1].data();
        const Return& back = returns_[n];
        if (!back.rack.empty()) {
            runRack(back.rack, l, r, frames);
            for (int i = 0; i < frames; ++i) {
                left[i] += l[i] * back.level;
                right[i] += r[i] * back.level;
            }
        }
        std::fill(l, l + frames, 0.0f);
        std::fill(r, r + frames, 0.0f);
    }
}

}  // namespace dropa
