#include "Player.h"

#include <algorithm>
#include <cmath>

#include "Drums.h"

namespace dropa {
namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kAttack = 0.005;   // 秒
constexpr double kDecay = 0.25;     // 秒
constexpr double kSustain = 0.6;
constexpr double kRelease = 0.08;   // 秒。ブツッと切れないようにする
constexpr double kGain = 0.16;
constexpr double kBassGain = 0.5;  // 808ベースの大きさ
constexpr double kSmooth = 0.008;   // 秒。音量を変えた時になじませる
constexpr float kDrumGain = 0.55f;
constexpr double kChoke = 0.012;    // 秒。ハイハットを閉じた時
constexpr double kHandStop = 0.06;  // 秒。シンバルを手で押さえた時

// 音声スレッドだけが大きくし、画面側は読むと 0 に戻す
void raise(std::atomic<float>& peak, float value) {
    float old = peak.load(std::memory_order_relaxed);
    while (value > old && !peak.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
}

}  // namespace

void Player::start(double sampleRate, double from) {
    sampleRate_ = sampleRate;
    metronome_.start(sampleRate, from);
    voices_.fill(Voice{});
    for (auto* list : {&slots_, &pendingSlots_}) {
        for (auto& slot : *list) {
            slot->instrument->prepare(sampleRate, kBlock);
            slot->instrument->reset();
            slot->eventCount = slot->heldCount = 0;
        }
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
        auditions_.reserve(kAuditions);
        pendingAuditions_.reserve(kAuditions);
        for (const auto& [note, seconds] : pendingAuditions_) {
            if (note.sample) retained_.insert(note.sample);
        }
        for (const auto* list : {&notes_, &pending_}) {
            for (const PlayNote& n : *list) {
                if (n.sample) retained_.insert(n.sample);
            }
        }
    }
    seekNotes(from);
}

void Player::setNotes(std::vector<PlayNote> notes) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const PlayNote& n : notes) {
        if (n.sample) retained_.insert(n.sample);
    }
    pending_ = std::move(notes);
    changed_ = true;
}

void Player::audition(const PlayNote& note, double seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pendingAuditions_.size() >= kAuditions) return;
    if (note.sample) retained_.insert(note.sample);
    pendingAuditions_.emplace_back(note, seconds);
}

void Player::setMix(Mix mix) {
    std::lock_guard<std::mutex> lock(mutex_);
    channelCount_ = std::min(mix.channels.size(), kMeters);
    pendingMix_ = std::move(mix);
    mixChanged_ = true;
}

void Player::setInstruments(const Instruments& instruments) {
    std::vector<std::unique_ptr<Slot>> slots;
    for (const auto& [track, instrument] : instruments) {
        if (!instrument) continue;
        instrument->prepare(sampleRate_, kBlock);
        auto slot = std::make_unique<Slot>();
        slot->instrument = instrument;
        slot->strip.track = track;
        slots.push_back(std::move(slot));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    pendingSlots_ = std::move(slots);
    slotsChanged_ = true;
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

// 今の Mix から、この音の目標の音量を決める
void Player::aim(Voice& v) const {
    v.channel = -1;
    v.toLeft = v.toRight = mix_.channels.empty() ? 1.0f : 0.0f;  // 消したトラックの音は鳴らさない
    for (std::size_t i = 0; i < mix_.channels.size(); ++i) {
        if (mix_.channels[i].track != v.track) continue;
        v.toLeft = mix_.channels[i].left;
        v.toRight = mix_.channels[i].right;
        v.channel = static_cast<int>(i);
        break;
    }
}

void Player::takePending() {
    // 音声スレッドは待たない。取れなければ次の回で受け取る
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock) return;
    const bool newSlots = slotsChanged_;
    if (newSlots) {
        slots_.swap(pendingSlots_);
        slotsChanged_ = false;
    }
    if (mixChanged_) {
        mix_.channels.swap(pendingMix_.channels);
        mix_.master = pendingMix_.master;
        mixChanged_ = false;
        for (Voice& v : voices_) aim(v);
        for (auto& slot : slots_) aim(slot->strip);
    }
    if (newSlots) {
        for (auto& slot : slots_) {
            aim(slot->strip);
            slot->strip.left = slot->strip.toLeft;
            slot->strip.right = slot->strip.toRight;
        }
    }
    auditions_.swap(pendingAuditions_);
    for (const auto& [note, seconds] : auditions_) {
        if (Voice* voice = startVoice(note, 0)) voice->hold = seconds;
    }
    auditions_.clear();
    if (!changed_) return;
    notes_.swap(pending_);  // 古い方の解放は、次の setNotes(画面側)で行われる
    changed_ = false;
    seekNotes(metronome_.position());
}

// position より前に始まる音は、鳴らし直さない
void Player::seekNotes(double position) {
    next_ = std::lower_bound(notes_.begin(), notes_.end(), position,
                             [](const PlayNote& n, double p) { return n.start < p - 1e-9; }) -
            notes_.begin();
}

// ハイハットを閉じたら、開いて鳴っている音を止める
void Player::choke(const PlayNote& note) {
    for (Voice& v : voices_) {
        if (v.active && v.sample && v.track == note.track && drums::chokes(note.pitch, v.pitch)) {
            v.fade = 1.0 / (kChoke * sampleRate_);
        }
    }
}

// 音源を差し込んだトラックの音は、そちらへ頼む
bool Player::startOnInstrument(const PlayNote& note, int offset) {
    for (auto& slot : slots_) {
        if (slot->strip.track != note.track) continue;
        if (slot->heldCount < slot->held.size()) {
            slot->held[slot->heldCount++] = {note.end, note.pitch};
            slot->push(offset, note.pitch, true);
        }
        return true;
    }
    return false;
}

void Player::releaseDue(double position, int offset) {
    for (auto& slot : slots_) {
        for (std::size_t i = 0; i < slot->heldCount;) {
            if (position + 1e-9 < slot->held[i].first) {
                ++i;
                continue;
            }
            slot->push(offset, slot->held[i].second, false);
            slot->held[i] = slot->held[--slot->heldCount];
        }
    }
}

void Player::playInstruments(int frames, float* left, float* right) {
    for (auto& slot : slots_) {
        std::fill_n(slot->left.begin(), frames, 0.0f);
        std::fill_n(slot->right.begin(), frames, 0.0f);
        slot->instrument->process(slot->events.data(), slot->eventCount, slot->left.data(), slot->right.data(), frames);
        slot->eventCount = 0;
        for (int i = 0; i < frames; ++i) {
            offset_ = i;
            // 壊れた値を返す音源があっても、ほかの音は止めない
            const float l = std::isfinite(slot->left[i]) ? slot->left[i] : 0.0f;
            const float r = std::isfinite(slot->right[i]) ? slot->right[i] : 0.0f;
            mixVoice(slot->strip, l, r, left[i], right[i]);
        }
    }
}

Player::Voice* Player::startVoice(const PlayNote& note, int offset) {
    if (note.sample) choke(note);
    else if (startOnInstrument(note, offset)) return nullptr;
    if (note.bass808) {  // 808 は一度に1音。前の音は短く消す
        for (Voice& v : voices_) {
            if (v.active && v.is808 && v.track == note.track) v.bass.cut();
        }
    }
    // 空きが無ければ、一番古い音を止めて使う
    Voice* voice = &voices_[0];
    for (Voice& v : voices_) {
        if (!v.active) {
            voice = &v;
            break;
        }
        if (v.age > voice->age) voice = &v;
    }
    const double frequency = 440.0 * std::pow(2.0, (note.pitch - 69) / 12.0);
    *voice = {true, 0.0, frequency / sampleRate_, note.end, 0.0, 0.0, note.track};
    voice->pitch = note.pitch;
    if (note.sample) {
        voice->sample = note.sample.get();
        voice->step = note.sample->rate / sampleRate_;
        voice->level = 1.0;
        voice->stop = note.stop;
    }
    if (note.bass808) {
        voice->is808 = true;
        voice->bass.start(frequency, sampleRate_, note.knobs808);
    }
    aim(*voice);
    voice->left = voice->toLeft;
    voice->right = voice->toRight;
    return voice;
}

void Player::synthSample(double position, float& left, float& right) {
    for (Voice& v : voices_) {
        if (!v.active) continue;
        if (v.sample) {
            v.active = sampleSample(v, position, left, right);
            continue;
        }
        const bool held = v.hold > 0.0 ? v.age < v.hold : position + 1e-9 < v.end;
        if (v.is808) {
            const float sample = static_cast<float>(kBassGain) * v.bass.next(held);
            mixVoice(v, sample, sample, left, right);
            v.active = !v.bass.done();
            v.age += 1.0 / sampleRate_;
            continue;
        }
        if (held) {
            v.level = v.age < kAttack ? v.age / kAttack
                                      : kSustain + (1.0 - kSustain) * std::exp(-(v.age - kAttack) / kDecay);
        } else {
            v.level -= 1.0 / (kRelease * sampleRate_);
            if (v.level <= 0.0) {
                v.active = false;
                continue;
            }
        }
        const double w = kTau * v.phase;
        const float sample = static_cast<float>(
            kGain * v.level * (std::sin(w) + 0.3 * std::sin(2 * w) + 0.12 * std::sin(3 * w)));
        mixVoice(v, sample, sample, left, right);
        v.phase += v.step;
        v.phase -= std::floor(v.phase);
        v.age += 1.0 / sampleRate_;
    }
}

// トラックの音量と左右を掛けて足し、メーターにも知らせる
void Player::mixVoice(Voice& v, float sample_left, float sample_right, float& left, float& right) {
    const float smooth = static_cast<float>(1.0 / (kSmooth * sampleRate_));
    v.left += (v.toLeft - v.left) * smooth;
    v.right += (v.toRight - v.right) * smooth;
    left += sample_left * v.left;
    right += sample_right * v.right;
    if (v.channel >= 0 && v.channel < static_cast<int>(kMeters)) {
        float* bus = bus_.data() + static_cast<std::size_t>(v.channel) * 2 * kBlock;
        bus[offset_] += sample_left * v.left;
        bus[kBlock + offset_] += sample_right * v.right;
    }
}

bool Player::sampleSample(Voice& v, double position, float& left, float& right) {
    const Sample& s = *v.sample;
    const std::size_t channels = s.channels == 2 ? 2 : 1;
    const std::size_t frames = s.data.size() / channels;
    const std::size_t at = static_cast<std::size_t>(v.cursor);
    if (at >= frames) return false;
    if (v.stop && v.fade == 0.0 && position + 1e-9 >= v.end) v.fade = 1.0 / (kHandStop * sampleRate_);
    v.level -= v.fade;
    if (v.level <= 0.0) return false;
    const float t = static_cast<float>(v.cursor - at);
    const auto read = [&](std::size_t channel) {
        const float a = s.data[at * channels + channel];
        const float b = at + 1 < frames ? s.data[(at + 1) * channels + channel] : 0.0f;
        return (a + (b - a) * t) * kDrumGain * static_cast<float>(v.level);
    };
    mixVoice(v, read(0), read(channels - 1), left, right);
    v.cursor += v.step;
    v.age += 1.0 / sampleRate_;
    return true;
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
        for (int i = 0; i < count; ++i) {
            const double position = positions[i] = metronome_.position();
            releaseDue(position, i);
            while (next_ < notes_.size() && notes_[next_].start <= position + 1e-9) startVoice(notes_[next_++], i);
            mixLeft[i] = mixRight[i] = 0.0f;
            offset_ = i;
            synthSample(position, mixLeft[i], mixRight[i]);
            clicks[i] = metronome_.nextSample();
        }
        playInstruments(count, mixLeft.data(), mixRight.data());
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
