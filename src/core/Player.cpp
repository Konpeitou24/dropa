#include "Player.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kAttack = 0.005;   // 秒
constexpr double kDecay = 0.25;     // 秒
constexpr double kSustain = 0.6;
constexpr double kRelease = 0.08;   // 秒。ブツッと切れないようにする
constexpr double kGain = 0.16;

}  // namespace

void Player::start(double sampleRate) {
    sampleRate_ = sampleRate;
    metronome_.start(sampleRate);
    voices_.fill(Voice{});
    next_ = 0;
}

void Player::setNotes(std::vector<PlayNote> notes) {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = std::move(notes);
    changed_ = true;
}

void Player::takePending() {
    // 音声スレッドは待たない。取れなければ次の回で受け取る
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock || !changed_) return;
    notes_.swap(pending_);  // 古い方の解放は、次の setNotes(画面側)で行われる
    changed_ = false;
    const double position = metronome_.position();
    next_ = std::lower_bound(notes_.begin(), notes_.end(), position,
                             [](const PlayNote& n, double p) { return n.start < p - 1e-9; }) -
            notes_.begin();
}

void Player::startVoice(const PlayNote& note) {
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
    *voice = {true, 0.0, frequency / sampleRate_, note.end, 0.0, 0.0};
}

float Player::synthSample(double position) {
    double mix = 0.0;
    for (Voice& v : voices_) {
        if (!v.active) continue;
        if (position + 1e-9 < v.end) {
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
        mix += v.level * (std::sin(w) + 0.3 * std::sin(2 * w) + 0.12 * std::sin(3 * w));
        v.phase += v.step;
        v.phase -= std::floor(v.phase);
        v.age += 1.0 / sampleRate_;
    }
    return static_cast<float>(kGain * mix);
}

void Player::render(float* interleaved, int frames, int channels) {
    takePending();
    for (int i = 0; i < frames; ++i) {
        const double position = metronome_.position();
        while (next_ < notes_.size() && notes_[next_].start <= position + 1e-9) startVoice(notes_[next_++]);
        const float synth = synthSample(position);
        const float sample = std::clamp(metronome_.nextSample() + synth, -1.0f, 1.0f);
        for (int c = 0; c < channels; ++c) *interleaved++ = sample;
    }
}

}  // namespace dropa
