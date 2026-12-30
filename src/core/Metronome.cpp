#include "Metronome.h"

#include <cmath>

namespace dropa {
namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kAttack = 0.0005;  // 秒。立ち上がりのプツッという雑音を防ぐ
constexpr double kDecay = 0.006;    // 秒。短く切れるクリック音にする
constexpr double kLength = 0.040;

// 4拍子の強弱: 高い・低い・中くらい(低いより少し高い)・低い
struct Click { double frequency, level; };
constexpr Click kClicks[Metronome::kBeatsPerBar] = {
    {1760.0, 0.70}, {1175.0, 0.45}, {1319.0, 0.52}, {1175.0, 0.45}};

}  // namespace

void Metronome::start(double sampleRate, double from) {
    sampleRate_ = sampleRate;
    position_ = from;
    now_ = from;
    nextBeat_ = static_cast<long long>(std::ceil(from - 1e-9));
    beat_ = static_cast<long long>(from);
    age_ = -1;
}

void Metronome::jump(double to) {
    position_ = to;
    now_ = to;
    nextBeat_ = static_cast<long long>(std::ceil(to - 1e-9));
    beat_ = static_cast<long long>(to);
}

float Metronome::nextSample() {
    // 1e-9 は足し算の誤差で拍が1サンプル遅れるのを防ぐ
    if (position_ + 1e-9 >= static_cast<double>(nextBeat_)) {
        const int inBar = static_cast<int>(nextBeat_ % kBeatsPerBar);
        beat_ = nextBeat_++;
        if (click_) {
            age_ = 0;
            frequency_ = kClicks[inBar].frequency;
            level_ = kClicks[inBar].level;
        }
    }
    position_ += bpm_ / 60.0 / sampleRate_;
    now_.store(position_, std::memory_order_relaxed);

    if (age_ < 0) return 0.0f;
    const double t = age_++ / sampleRate_;
    if (t >= kLength) {
        age_ = -1;
        return 0.0f;
    }
    const double envelope = (t < kAttack ? t / kAttack : 1.0) * std::exp(-t / kDecay);
    return static_cast<float>(level_ * envelope * std::sin(kTau * frequency_ * t));
}

void Metronome::render(float* interleaved, int frames, int channels) {
    for (int i = 0; i < frames; ++i) {
        const float sample = nextSample();
        for (int c = 0; c < channels; ++c) *interleaved++ = sample;
    }
}

}  // namespace dropa
