// 再生が音の準備を待った時の記録と打ち切り
#include "Player.h"

#include <algorithm>

namespace dropa {

// 鳴り始める前: 1小節も進まない時間が長ければ、回し続けずに止めてもらう
void Player::waitedAtStart(int frames, double limit) {
    if (lackingBars_ != startLacking_) {
        startLacking_ = lackingBars_;
        startWaited_ = 0;
    }
    startWaited_ += frames;
    if (timedOut_ || startWaited_ <= std::max(kStartLimit, limit) * sampleRate_) return;
    ++stalls_;
    stallBar_ = static_cast<int>(metronome_.position() / Metronome::kBeatsPerBar) + 1;
    stallTrack_ = lacking_ ? lacking_->track() : -1;
    longestStall_ = static_cast<long long>(startWaited_ * 1000 / sampleRate_);
    timedOut_ = true;
}

std::string Player::stallReport() const {
    if (stalls_ == 0) return {};
    return "paused " + std::to_string(stalls_.load()) + " times, longest " + std::to_string(longestStall_.load()) +
           " ms, last at bar " + std::to_string(stallBar_.load()) + " waiting for track " +
           std::to_string(stallTrack_.load()) + (timedOut_ ? ", stopped" : "");
}

}  // namespace dropa
