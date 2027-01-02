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

void Player::unload() {
    lookahead_.clear();
    std::lock_guard<std::mutex> lock(mutex_);
    tracks_.clear();
    pendingTracks_.clear();
    tracksChanged_ = false;
    pendingAuditions_.clear();
    auditions_.clear();
    registry_.clear();
    masterRack_.clear();
    pendingMasterRack_.clear();
    masterRackChanged_ = false;
    returns_ = {};
    pendingReturns_ = {};
    retained_.clear();
    kept_.clear();
    sent_.clear();
    readers_.clear();
    lacking_ = nullptr;
    pending_ = false;
    loading_ = -1;
}

void Player::start(double sampleRate, double from) {
    sampleRate_ = sampleRate;
    metronome_.start(sampleRate, from);
    count_.start(sampleRate);
    countLeft_ = countNext_;
    countNext_ = 0;
    // 出力の速さが変わったら、先読みした音は作り直す
    std::map<int, std::vector<PlayNote>> stale;
    for (const auto& [id, cache] : lookahead_.latest()) {
        if (cache->rate() != sampleRate) stale[id] = {};
    }
    if (!stale.empty()) {
        lookahead_.cancel();
        for (const auto& [id, reader] : readers_) reader.instrument->prepare(sampleRate, kBlock);
        for (const auto& [id, cache] : lookahead_.latest()) stale[id] = cache->notes();
        refresh(std::move(stale), metronome_.bpm());
        std::lock_guard<std::mutex> lock(mutex_);
        publishCaches();
    }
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
        for (auto& [id, plugin] : plugins_) plugin->prepare(sampleRate);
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
            track->strip.send = track->strip.toSend;
        }
        for (auto& line : sendBuffer_) line.fill(0.0f);
        lookahead_.resume(from);
        for (auto& [id, track] : registry_) {
            track->cache = track->next = track->pendingCache;
            track->old.reset();
            track->fade = kFade;
        }
        tracks_.clear();
        for (auto& [id, track] : registry_) tracks_.push_back(track.get());
        tracksChanged_ = false;
    }
    holding_ = true;
    fresh_ = true;
    started_ = false;
    stalled_ = 0;
    startWaited_ = 0;
    startLacking_ = -1;
    timedOut_ = false;
    stalls_ = 0;
    longestStall_ = 0;
    startTrack_ = -1;
    loading_ = cacheReady() ? -1 : 0;
}

// 今の先読みを各トラックへ渡す
void Player::publishCaches() {
    const Lookahead::Tracks& latest = lookahead_.latest();
    for (auto& [id, t] : registry_) {
        const auto found = latest.find(id);
        t->pendingCache = found == latest.end() ? nullptr : found->second;
        if (t->pendingCache) kept_.push_back(t->pendingCache);
    }
    // 誰も使わなくなった分は、こちら(画面側)で手放す
    std::sort(kept_.begin(), kept_.end());
    kept_.erase(std::unique(kept_.begin(), kept_.end()), kept_.end());
    kept_.erase(std::remove_if(kept_.begin(), kept_.end(), [](const auto& c) { return c.use_count() == 1; }), kept_.end());
}

// 上限を超えるトラックと差し込み音源は外して、先読みを作り直す
void Player::refresh(std::map<int, std::vector<PlayNote>> notes, double bpm) {
    double bytes = 0.0;
    for (auto it = notes.begin(); it != notes.end();) {
        double end = 0.0;
        for (const PlayNote& n : it->second) end = std::max(end, n.end);
        const double size = (end + Metronome::kBeatsPerBar) * 60.0 / bpm * sampleRate_ * 2 * sizeof(float);
        const bool plugin = instrumentTracks_.count(it->first) || externalTracks_.count(it->first);
        if ((plugin && !readers_.count(it->first)) || bytes + size > kCacheBytes) {
            it = notes.erase(it);
            continue;
        }
        bytes += size;
        ++it;
    }
    lookahead_.update(std::move(notes), bpm, sampleRate_, static_cast<double>(metronome_.beat()), readers_);
    pending_ = true;
}

void Player::setBpm(double bpm) {
    metronome_.setBpm(bpm);
    std::map<int, std::vector<PlayNote>> notes;
    for (const auto& [id, cache] : lookahead_.latest()) {
        if (cache->bpm() == bpm) return;
        notes[id] = cache->notes();
    }
    if (notes.empty()) return;
    refresh(std::move(notes), bpm);
    std::lock_guard<std::mutex> lock(mutex_);
    publishCaches();
}

std::vector<TrackWave> Player::takeWaves() {
    // 作り終えたかは、集める前に見る(見た後に出来た分は、次の回で渡る)
    bool pending = false;
    for (const auto& [id, cache] : lookahead_.latest()) pending = pending || !cache->complete();
    std::vector<TrackWave> waves;
    for (const auto& [id, cache] : lookahead_.latest()) {
        const auto [entry, fresh] = sent_.try_emplace(id);
        auto& sent = entry->second;
        TrackWave wave{id, cache->bars(), {}};
        const bool resized = fresh || static_cast<int>(sent.size()) != cache->bars();
        sent.resize(cache->bars());
        for (int bar = 0; bar < cache->bars(); ++bar) {
            std::pair<bool, CachedTrack::Peaks> now{cache->has(bar), nullptr};
            if (now.first) now.second = cache->peaks(bar);
            if (now == sent[bar]) continue;
            sent[bar] = now;
            wave.set.emplace_back(bar, now.second);
        }
        if (resized || !wave.set.empty()) waves.push_back(std::move(wave));
    }
    for (auto it = sent_.begin(); it != sent_.end();) {  // 消えたトラック
        if (lookahead_.latest().count(it->first)) {
            ++it;
            continue;
        }
        waves.push_back({it->first, 0, {}});
        it = sent_.erase(it);
    }
    pending_ = pending;
    return waves;
}

int Player::lookaheadMillis() const {
    int total = 0;
    for (const auto& [id, cache] : lookahead_.latest()) total += cache->buildMillis();
    return total;
}

// どのトラックも、今の位置の分がそろっていれば true
bool Player::cacheReady() {
    const double bpm = metronome_.bpm(), position = metronome_.position();
    const double end = position + kBlock * bpm / 60.0 / sampleRate_;  // このまとまりで進む先
    const int need = holding_ ? kLeadBars : 1;
    int ready = 0, wanted = 0;
    bool stale = false;
    lacking_ = nullptr;
    lackingBars_ = 0;
    for (Lane* t : tracks_) {
        // 作り直した音は、今の位置の分が出来てから差し替える(それまでは前の音を鳴らし続ける)
        if (t->next != t->cache) {
            const bool alike = t->cache && t->next && t->cache->bpm() == t->next->bpm();
            if (!alike || t->next->readyCount(t->next->barOf(t->next->frameAt(position)), kLeadBars) == kLeadBars) {
                t->old = alike ? t->cache : nullptr;
                t->fade = alike ? 0 : kFade;
                t->cache = t->next;
            }
        }
        if (!t->cache) continue;
        stale = stale || t->cache->bpm() != bpm;
        const int bar = t->cache->barOf(t->cache->frameAt(position));
        const int span = std::max(need, t->cache->barOf(t->cache->frameAt(end)) - bar + 1);  // 小節の切れ目の手前で止まる
        const int have = t->cache->readyCount(bar, span);
        ready += have;
        wanted += span;
        if (have < span && (!lacking_ || t->cache->millisPerBar() > lacking_->millisPerBar())) lacking_ = t->cache.get();
        lackingBars_ += span - have;
    }
    holding_ = stale || ready < wanted;
    if (holding_ && !started_ && lacking_) startTrack_ = lacking_->track();
    if (holding_) loading_ = wanted ? std::min(99, ready * 100 / wanted) : 0;
    return !holding_;
}

// 鳴り始めた後に待っている。長すぎる(長くなると分かる)時は、画面側に止めてもらう
void Player::waited(int frames) {
    const double limit = waitSeconds_.load();
    if (!started_) {  // 鳴り始める前: 1小節も進まない時間が長ければ、回し続けずに止めてもらう
        if (lackingBars_ != startLacking_) {
            startLacking_ = lackingBars_;
            startWaited_ = 0;
        }
        startWaited_ += frames;
        if (!timedOut_ && startWaited_ > std::max(kStartLimit, limit) * sampleRate_) {
            ++stalls_;
            stallBar_ = static_cast<int>(metronome_.position() / Metronome::kBeatsPerBar) + 1;
            stallTrack_ = lacking_ ? lacking_->track() : -1;
            longestStall_ = static_cast<long long>(startWaited_ * 1000 / sampleRate_);
            timedOut_ = true;
        }
        return;
    }
    if (!lacking_) return;
    if (stalled_ == 0) {
        ++stalls_;
        const double bar = metronome_.position() / Metronome::kBeatsPerBar;
        stallBar_ = static_cast<int>(bar) + 1;
        stallTrack_ = lacking_->track();
        if (lacking_->millisPerBar() * lackingBars_ > limit * 1000.0) timedOut_ = true;
    }
    stalled_ += frames;
    const long long millis = static_cast<long long>(stalled_ * 1000 / sampleRate_);
    if (millis > longestStall_) longestStall_ = millis;
    if (stalled_ > limit * sampleRate_) timedOut_ = true;
}

std::string Player::stallReport() const {
    if (stalls_ == 0) return {};
    return "paused " + std::to_string(stalls_.load()) + " times, longest " + std::to_string(longestStall_.load()) +
           " ms, last at bar " + std::to_string(stallBar_.load()) + " waiting for track " +
           std::to_string(stallTrack_.load()) + (timedOut_ ? ", stopped" : "");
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
    // 先読みする音は裏で作る方へ渡し、再生側の並びは空にする(試し聞きは今まで通り)
    if (lookaheadOn_) refresh(byTrack, metronome_.bpm());
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [id, list] : byTrack) {
        lane(id);
        for (const PlayNote& n : list) {
            if (n.sample) retained_.insert(n.sample);
        }
    }
    publishCaches();
    for (auto& [id, t] : registry_) {
        const auto found = byTrack.find(id);
        if (found != byTrack.end() && !t->pendingCache) t->notes = std::move(found->second);
        else t->notes.clear();
        t->notesChanged = true;
    }
}

void Player::releaseInstruments() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, track] : registry_) track->renderer.release();
}

void Player::dropAuditions() {
    std::lock_guard<std::mutex> lock(mutex_);
    pendingAuditions_.clear();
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
    setRacks(mix);
    pendingMix_ = std::move(mix);
    mixChanged_ = true;
}

void Player::setInstruments(const Instruments& instruments) {
    for (const auto& [id, instrument] : instruments) {
        if (instrument) instrument->prepare(sampleRate_, kBlock);
    }
    instrumentTracks_.clear();
    for (const auto& [id, instrument] : instruments) {
        if (instrument) instrumentTracks_.insert(id);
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
    s.points = nullptr;
    s.toSend = {};
    s.toLeft = s.toRight = mix_.channels.empty() ? 1.0f : 0.0f;  // 消したトラックの音は鳴らさない
    for (std::size_t i = 0; i < mix_.channels.size(); ++i) {
        if (mix_.channels[i].track != t.renderer.track()) continue;
        s.toLeft = mix_.channels[i].left;
        s.toRight = mix_.channels[i].right;
        s.toSend = mix_.channels[i].sends;
        if (!mix_.channels[i].points.empty()) s.points = &mix_.channels[i].points;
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
    const bool newMix = mixChanged_;
    if (newMix) {
        mix_.channels.swap(pendingMix_.channels);
        mix_.master = pendingMix_.master;
        mixChanged_ = false;
    }
    if (masterRackChanged_) {
        masterRack_.swap(pendingMasterRack_);
        for (std::size_t n = 0; n < kMaxSends; ++n) {
            returns_[n].rack.swap(pendingReturns_[n].rack);
            returns_[n].level = pendingReturns_[n].level;
        }
        masterRackChanged_ = false;
    }
    for (Lane* t : tracks_) {
        if (t->rackChanged) {
            t->rack.swap(t->pendingRack);
            t->rackChanged = false;
        }
        t->next = t->pendingCache;  // 持ち主は kept_ なので、ここでは解放されない
        const bool newInstrument = t->instrumentChanged;
        if (newInstrument) {
            t->renderer.swapInstrument(t->instrument);
            t->instrumentChanged = false;
        }
        if (newMix || newTracks || newInstrument) {
            aim(*t);
            // 鳴っていないトラックは、なじませずに合わせる(次の音の出だしが欠けないように)
            // 先読みで鳴っているトラックは、声が無くても鳴っている
            const bool cached = t->cache != nullptr;
            if (newInstrument || fresh_ || (!cached && !t->renderer.sounding())) {
                t->strip.left = t->strip.toLeft;
                t->strip.right = t->strip.toRight;
                t->strip.send = t->strip.toSend;
                t->strip.automation = -1.0f;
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
    if (t.cache) {
        for (int i = 0; i < frames; ++i) {
            float l = 0.0f, r = 0.0f;
            t.cache->add(t.cache->frameAt(positions[i]), l, r);
            if (t.old && t.fade < kFade) {
                float beforeL = 0.0f, beforeR = 0.0f;
                t.old->add(t.old->frameAt(positions[i]), beforeL, beforeR);
                const float mix = static_cast<float>(++t.fade) / kFade;
                l = beforeL + (l - beforeL) * mix;
                r = beforeR + (r - beforeR) * mix;
            }
            if (fadeAt_ > 0.0) {  // 繰り返しの切れ目でプツッと言わないように、直前だけ絞る
                const double fade = metronome_.bpm() / 60.0 / sampleRate_ * kFade;
                const float gain = static_cast<float>(std::clamp((fadeAt_ - positions[i]) / fade, 0.0, 1.0));
                l *= gain;
                r *= gain;
            }
            dryLeft[i] += l;
            dryRight[i] += r;
        }
    }
    runRack(t.rack, dryLeft.data(), dryRight.data(), frames);
    Strip& s = t.strip;
    const float smooth = static_cast<float>(1.0 / (kSmooth * sampleRate_));
    float* bus = s.channel >= 0 && s.channel < static_cast<int>(kMeters)
                     ? bus_.data() + static_cast<std::size_t>(s.channel) * 2 * kBlock
                     : nullptr;
    for (int i = 0; i < frames; ++i) {
        s.left += (s.toLeft - s.left) * smooth;
        s.right += (s.toRight - s.right) * smooth;
        const float moved = s.points ? automationGain(*s.points, positions[i]) : 1.0f;
        s.automation = s.automation < 0.0f ? moved : s.automation + (moved - s.automation) * smooth;
        const float l = dryLeft[i] * s.left * s.automation, r = dryRight[i] * s.right * s.automation;
        left[i] += l;
        right[i] += r;
        if (bus) {
            bus[i] += l;
            bus[kBlock + i] += r;
        }
        for (std::size_t n = 0; n < kMaxSends; ++n) {  // 音量と左右の後から分ける
            s.send[n] += (s.toSend[n] - s.send[n]) * smooth;
            sendBuffer_[n * 2][i] += l * s.send[n];
            sendBuffer_[n * 2 + 1][i] += r * s.send[n];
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
        int count = std::min(frames, kBlock);
        // 繰り返しの終わりをまたがないように区切る。終わりより後ろから鳴らした時は、そのまま進む
        const double from = loopFrom_.load(), to = loopTo_.load();
        const bool looping = to > from && metronome_.position() < to - 1e-9;
        if (looping) {
            const double left = (to - metronome_.position()) / (metronome_.bpm() / 60.0 / sampleRate_);
            if (left < count) count = std::max(1, static_cast<int>(std::ceil(left - 1e-6)));
        }
        fadeAt_ = looping ? to : 0.0;
        if (!cacheReady()) {  // 出来るまで位置を進めずに、無音で待つ
            waited(frames);
            std::fill(interleaved, interleaved + static_cast<std::size_t>(frames) * channels, 0.0f);
            break;
        }
        loading_ = -1;
        fresh_ = false;
        started_ = true;
        stalled_ = 0;
        if (const double left = countLeft_.load(); left > 0.0) {  // 数えている間は、クリックだけ
            count_.setBpm(metronome_.bpm());
            const double step = metronome_.bpm() / 60.0 / sampleRate_;
            const int n = std::min(frames, std::max(1, static_cast<int>(std::ceil(left / step - 1e-6))));
            for (int i = 0; i < n; ++i) {
                const float click = count_.nextSample();
                for (int c = 0; c < channels; ++c) *interleaved++ = c < 2 ? click : 0.0f;
            }
            countLeft_ = left - n * step > 1e-6 ? left - n * step : 0.0;
            frames -= n;
            continue;
        }
        for (int i = 0; i < count; ++i) {
            positions[i] = metronome_.position();
            mixLeft[i] = mixRight[i] = 0.0f;
            clicks[i] = metronome_.nextSample();
        }
        for (Lane* t : tracks_) mixTrack(*t, positions.data(), count, mixLeft.data(), mixRight.data());
        meterChannels(count);
        runSends(mixLeft.data(), mixRight.data(), count);
        runRack(masterRack_, mixLeft.data(), mixRight.data(), count);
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
        if (looping && metronome_.position() >= to - 1e-9) {
            const double length = metronome_.position() - from;
            metronome_.jump(from);
            for (Lane* t : tracks_) t->renderer.wrap(length, from);
        }
    }
    raise(output_[0], peak[0]);
    raise(output_[1], peak[1]);
    raise(outputTrue_[0], truePeak[0]);
    raise(outputTrue_[1], truePeak[1]);
}

}  // namespace dropa
