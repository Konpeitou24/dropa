#include "Player.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {

constexpr double kSmooth = 0.008;   // 秒。音量を変えた時になじませる

// 音声スレッドだけが大きくし、画面側は読むと 0 に戻す
void raise(std::atomic<float>& peak, float value) {
    float old = peak.load(std::memory_order_relaxed);
    while (value > old && !peak.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
}

}  // namespace

void Player::start(double sampleRate, double from) {
    sampleRate_ = sampleRate;
    metronome_.start(sampleRate, from);
    for (auto& peak : peaks_) peak = 0.0f;
    for (auto& peak : output_) peak = 0.0f;
    for (auto& peak : truePeaks_) peak = 0.0f;
    for (auto& peak : outputTrue_) peak = 0.0f;
    for (auto& detector : channelTrue_) detector.reset();
    for (auto& detector : masterTrue_) detector.reset();
    std::fill(bus_.begin(), bus_.end(), 0.0f);
    master_ = mix_.master;
    waveWritten_ = waveRead_ = 0;
    waveBin_ = -1;
    {
        // 音声スレッドが動く前なので、使い終わった音をここで手放せる
        std::lock_guard<std::mutex> lock(mutex_);
        retained_.clear();
        auditions_.reserve(kAuditions);
        pendingAuditions_.reserve(kAuditions);
        for (const Audition& audition : pendingAuditions_) {
            if (audition.note.sample) retained_.insert(audition.note.sample);
        }
        for (auto& [id, track] : registry_) {
            for (const auto* list : {&track->renderer.notes(), &std::as_const(track->notes)}) {
                for (const PlayNote& n : *list) {
                    if (n.sample) retained_.insert(n.sample);
                }
            }
            track->renderer.start(sampleRate);
            if (track->instrumentChanged && track->instrument) {
                track->instrument->prepare(sampleRate, kBlock);
                track->instrument->reset();
            }
            track->renderer.seek(from);
            aim(*track);
            track->strip.left = track->strip.toLeft;
            track->strip.right = track->strip.toRight;
        }
        lookahead_.resume(from);
        cache_ = next_ = pendingCache_;
        old_.reset();
        cacheChanged_ = false;
        fade_ = kFade;
    }
    holding_ = true;
    fresh_ = true;
    loading_ = cacheReady() ? -1 : 0;
}

void Player::setCacheTrack(int track) {
    if (track == cacheTrack_) return;
    cacheTrack_ = track;
    lookahead_.clear();
    std::lock_guard<std::mutex> lock(mutex_);
    publishCache(nullptr);
}

void Player::publishCache(std::shared_ptr<CachedTrack> cache) {
    if (cache) kept_.push_back(cache);
    pendingCache_ = std::move(cache);
    cacheChanged_ = true;
    // 誰も使わなくなった分は、こちら(画面側)で手放す
    kept_.erase(std::remove_if(kept_.begin(), kept_.end(), [](const auto& c) { return c.use_count() == 1; }), kept_.end());
}

void Player::setBpm(double bpm) {
    metronome_.setBpm(bpm);
    const auto latest = lookahead_.latest();
    if (!latest || latest->bpm() == bpm) return;
    const auto cache = lookahead_.update(latest->track(), latest->notes(), bpm, sampleRate_,
                                         static_cast<double>(metronome_.beat()));
    std::lock_guard<std::mutex> lock(mutex_);
    publishCache(cache);
}

int Player::lookaheadMillis() const {
    const auto latest = lookahead_.latest();
    return latest ? latest->buildMillis() : 0;
}

bool Player::cacheReady() {
    const double bpm = metronome_.bpm();
    const auto barNow = [&](const CachedTrack& c) { return c.barOf(c.frameAt(metronome_.position())); };
    // 作り直した音は、今の位置の分が出来てから差し替える(それまでは前の音を鳴らし続ける)
    if (next_ != cache_ && (!next_ || !cache_ || cache_->bpm() != next_->bpm() || cache_->track() != next_->track() ||
                            next_->readyCount(barNow(*next_), kLeadBars) == kLeadBars)) {
        const bool blend = cache_ && next_ && cache_->bpm() == next_->bpm() && cache_->track() == next_->track();
        old_ = blend ? cache_ : nullptr;
        fade_ = blend ? 0 : kFade;
        cache_ = next_;
    }
    if (!cache_) {
        holding_ = false;
        return true;
    }
    if (cache_->bpm() != bpm) return false;
    const int bar = barNow(*cache_);
    const int need = holding_ ? kLeadBars : 1;
    const int ready = cache_->readyCount(bar, need);
    holding_ = ready < need;
    if (holding_) loading_ = std::min(99, ready * 100 / need);
    return !holding_;
}

Player::Lane& Player::lane(int id) {
    auto& found = registry_[id];
    if (!found) {
        found = std::make_unique<Lane>(id);
        found->renderer.start(sampleRate_);
        pendingTracks_.clear();
        for (auto& [key, value] : registry_) pendingTracks_.push_back(value.get());
        tracksChanged_ = true;
    }
    return *found;
}

void Player::setNotes(std::vector<PlayNote> notes) {
    std::map<int, std::vector<PlayNote>> byTrack;  // 並びは保たれる
    for (PlayNote& n : notes) byTrack[n.track].push_back(std::move(n));
    // 先読みするトラックの音は、裏で作る方へ渡す。再生側の並びは空にする(試し聞きは今まで通り)
    std::shared_ptr<CachedTrack> cache;
    const auto cached = byTrack.find(cacheTrack_);
    if (cacheTrack_ > 0 && cached != byTrack.end()) {
        cache = lookahead_.update(cacheTrack_, cached->second, metronome_.bpm(), sampleRate_,
                                  static_cast<double>(metronome_.beat()));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    publishCache(cache);
    for (const auto& [id, list] : byTrack) {
        lane(id);
        for (const PlayNote& n : list) {
            if (n.sample) retained_.insert(n.sample);
        }
    }
    for (auto& [id, t] : registry_) {
        const auto found = byTrack.find(id);
        if (found != byTrack.end() && !(cache && id == cacheTrack_)) t->notes = std::move(found->second);
        else t->notes.clear();
        t->notesChanged = true;
    }
}

void Player::audition(const PlayNote& note, double seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pendingAuditions_.size() >= kAuditions) return;
    if (note.sample) retained_.insert(note.sample);
    pendingAuditions_.push_back({&lane(note.track), note, seconds});
}

void Player::setMix(Mix mix) {
    std::lock_guard<std::mutex> lock(mutex_);
    channelCount_ = std::min(mix.channels.size(), kMeters);
    pendingMix_ = std::move(mix);
    mixChanged_ = true;
}

void Player::setInstruments(const Instruments& instruments) {
    for (const auto& [id, instrument] : instruments) {
        if (instrument) instrument->prepare(sampleRate_, kBlock);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [id, instrument] : instruments) {
        if (instrument) lane(id);
    }
    for (auto& [id, t] : registry_) {
        const auto found = instruments.find(id);
        t->instrument = found == instruments.end() ? nullptr : found->second;
        t->instrumentChanged = true;
    }
}

Levels Player::takeLevels() {
    Levels levels;
    for (std::size_t i = 0; i < channelCount_ * 2; i += 2) {
        levels.channels.push_back({peaks_[i].exchange(0.0f), peaks_[i + 1].exchange(0.0f)});
        levels.channelsTrue.push_back({truePeaks_[i].exchange(0.0f), truePeaks_[i + 1].exchange(0.0f)});
    }
    levels.left = output_[0].exchange(0.0f);
    levels.right = output_[1].exchange(0.0f);
    levels.leftTrue = outputTrue_[0].exchange(0.0f);
    levels.rightTrue = outputTrue_[1].exchange(0.0f);
    const std::size_t written = waveWritten_.load(std::memory_order_acquire);
    std::size_t read = waveRead_.load(std::memory_order_relaxed);
    for (; read != written; ++read) levels.wave.push_back(wave_[read % kWaveRing]);
    waveRead_.store(read, std::memory_order_release);
    return levels;
}

// 今の Mix から、このトラックの目標の音量を決める
void Player::aim(Lane& t) const {
    Strip& s = t.strip;
    s.channel = -1;
    s.toLeft = s.toRight = mix_.channels.empty() ? 1.0f : 0.0f;  // 消したトラックの音は鳴らさない
    for (std::size_t i = 0; i < mix_.channels.size(); ++i) {
        if (mix_.channels[i].track != t.renderer.track()) continue;
        s.toLeft = mix_.channels[i].left;
        s.toRight = mix_.channels[i].right;
        s.channel = static_cast<int>(i);
        break;
    }
}

void Player::takePending() {
    // 音声スレッドは待たない。取れなければ次の回で受け取る
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock) return;
    const bool newTracks = tracksChanged_;
    if (newTracks) {
        tracks_.swap(pendingTracks_);
        tracksChanged_ = false;
    }
    if (cacheChanged_) {
        next_ = pendingCache_;
        cacheChanged_ = false;
    }
    const bool newMix = mixChanged_;
    if (newMix) {
        mix_.channels.swap(pendingMix_.channels);
        mix_.master = pendingMix_.master;
        mixChanged_ = false;
    }
    for (Lane* t : tracks_) {
        const bool newInstrument = t->instrumentChanged;
        if (newInstrument) {
            t->renderer.swapInstrument(t->instrument);
            t->instrumentChanged = false;
        }
        if (newMix || newTracks || newInstrument) {
            aim(*t);
            // 鳴っていないトラックは、なじませずに合わせる(次の音の出だしが欠けないように)
            // 先読みで鳴っているトラックは、声が無くても鳴っている
            const bool cached = cache_ && cache_->track() == t->renderer.track();
            if (newInstrument || fresh_ || (!cached && !t->renderer.sounding())) {
                t->strip.left = t->strip.toLeft;
                t->strip.right = t->strip.toRight;
            }
        }
        if (t->notesChanged) {
            t->renderer.swapNotes(t->notes);
            t->notesChanged = false;
            t->renderer.seek(metronome_.position());
        }
    }
    auditions_.swap(pendingAuditions_);
    for (const Audition& a : auditions_) a.track->renderer.audition(a.note, a.seconds);
    auditions_.clear();
}

// トラックの音を作り、音量と左右を掛けて足し、メーターにも知らせる
void Player::mixTrack(Lane& t, const double* positions, int frames, float* left, float* right) {
    std::array<float, kBlock> dryLeft, dryRight;
    t.renderer.render(positions, frames, dryLeft.data(), dryRight.data());
    if (cache_ && cache_->track() == t.renderer.track()) {
        for (int i = 0; i < frames; ++i) {
            float l = 0.0f, r = 0.0f;
            cache_->add(cache_->frameAt(positions[i]), l, r);
            if (old_ && fade_ < kFade) {
                float beforeL = 0.0f, beforeR = 0.0f;
                old_->add(old_->frameAt(positions[i]), beforeL, beforeR);
                const float mix = static_cast<float>(++fade_) / kFade;
                l = beforeL + (l - beforeL) * mix;
                r = beforeR + (r - beforeR) * mix;
            }
            dryLeft[i] += l;
            dryRight[i] += r;
        }
    }
    Strip& s = t.strip;
    const float smooth = static_cast<float>(1.0 / (kSmooth * sampleRate_));
    float* bus = s.channel >= 0 && s.channel < static_cast<int>(kMeters)
                     ? bus_.data() + static_cast<std::size_t>(s.channel) * 2 * kBlock
                     : nullptr;
    for (int i = 0; i < frames; ++i) {
        s.left += (s.toLeft - s.left) * smooth;
        s.right += (s.toRight - s.right) * smooth;
        const float l = dryLeft[i] * s.left, r = dryRight[i] * s.right;
        left[i] += l;
        right[i] += r;
        if (bus) {
            bus[i] += l;
            bus[kBlock + i] += r;
        }
    }
}

void Player::meterChannels(int frames) {
    const std::size_t count = std::min(mix_.channels.size(), kMeters) * 2;
    for (std::size_t line = 0; line < count; ++line) {  // line = トラック * 2 + 左右
        float peak = 0.0f, truePeak = 0.0f;
        float* bus = bus_.data() + line * kBlock;
        for (int i = 0; i < frames; ++i) {
            const float value = std::isfinite(bus[i]) ? bus[i] : 0.0f;
            peak = std::max(peak, std::abs(value));
            truePeak = std::max(truePeak, channelTrue_[line].push(value));
            bus[i] = 0.0f;
        }
        raise(peaks_[line], peak);
        raise(truePeaks_[line], truePeak);
    }
}

// 区切りが変わったら、それまでの分を渡す。画面側が長く読まない時は捨てる
void Player::record(double position, float peak) {
    const int bin = static_cast<int>(position * kWavePerBeat + 1e-6);
    if (bin != waveBin_) {
        const std::size_t written = waveWritten_.load(std::memory_order_relaxed);
        if (waveBin_ >= 0 && written - waveRead_.load(std::memory_order_acquire) < kWaveRing) {
            wave_[written % kWaveRing] = {waveBin_, wavePeak_};
            waveWritten_.store(written + 1, std::memory_order_release);
        }
        waveBin_ = bin;
        wavePeak_ = 0.0f;
    }
    wavePeak_ = std::max(wavePeak_, peak);
}

void Player::render(float* interleaved, int frames, int channels) {
    takePending();
    const float smooth = static_cast<float>(1.0 / (kSmooth * sampleRate_));
    float peak[2] = {0.0f, 0.0f}, truePeak[2] = {0.0f, 0.0f};
    std::array<float, kBlock> mixLeft, mixRight, clicks;
    std::array<double, kBlock> positions;
    while (frames > 0) {
        const int count = std::min(frames, kBlock);
        if (!cacheReady()) {  // 出来るまで位置を進めずに、無音で待つ
            std::fill(interleaved, interleaved + static_cast<std::size_t>(frames) * channels, 0.0f);
            break;
        }
        loading_ = -1;
        fresh_ = false;
        for (int i = 0; i < count; ++i) {
            positions[i] = metronome_.position();
            mixLeft[i] = mixRight[i] = 0.0f;
            clicks[i] = metronome_.nextSample();
        }
        for (Lane* t : tracks_) mixTrack(*t, positions.data(), count, mixLeft.data(), mixRight.data());
        meterChannels(count);
        for (int i = 0; i < count; ++i) {
            float left = mixLeft[i], right = mixRight[i];
            // 壊れた値(NaN や無限大)は、耳とスピーカーを守るため無音にする
            if (!std::isfinite(left)) left = 0.0f;
            if (!std::isfinite(right)) right = 0.0f;
            master_ += (mix_.master - master_) * smooth;
            const float l = std::clamp(clicks[i] + left * master_, -1.0f, 1.0f);
            const float r = std::clamp(clicks[i] + right * master_, -1.0f, 1.0f);
            peak[0] = std::max(peak[0], std::abs(left * master_));  // メーターにクリック音は含めない
            peak[1] = std::max(peak[1], std::abs(right * master_));
            truePeak[0] = std::max(truePeak[0], masterTrue_[0].push(left * master_));
            truePeak[1] = std::max(truePeak[1], masterTrue_[1].push(right * master_));
            record(positions[i], std::max(std::abs(left), std::abs(right)) * master_);
            if (channels == 1) {
                *interleaved++ = (l + r) * 0.5f;
            } else {
                for (int c = 0; c < channels; ++c) *interleaved++ = c == 0 ? l : c == 1 ? r : 0.0f;
            }
        }
        frames -= count;
    }
    raise(output_[0], peak[0]);
    raise(output_[1], peak[1]);
    raise(outputTrue_[0], truePeak[0]);
    raise(outputTrue_[1], truePeak[1]);
}

}  // namespace dropa
