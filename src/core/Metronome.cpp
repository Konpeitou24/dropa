#include "Metronome.h"

#include <cmath>

namespace dropa {
namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kAttack = 0.0005;  // 秒。立ち上がりのプツッという雑音を防ぐ
constexpr double kDecay = 0.006;    // 秒。短く切れるクリック音にする
constexpr double kLength = 0.040;

}  // namespace

void Metronome::start(double sampleRate) {
    sampleRate_ = sampleRate;
    position_ = 0.0;
    nextBeat_ = 0;
    beat_ = 0;
    age_ = -1;
}

float Metronome::nextSample() {
    // 1e-9 は足し算の誤差で拍が1サンプル遅れるのを防ぐ
    if (position_ + 1e-9 >= static_cast<double>(nextBeat_)) {
        const bool accent = nextBeat_ % kBeatsPerBar == 0;
        beat_ = nextBeat_++;
        if (click_) {
            age_ = 0;
            frequency_ = accent ? 1760.0 : 1175.0;  // 小節の頭は高くする
            level_ = accent ? 0.7 : 0.45;
        }
    }
    position_ += bpm_ / 60.0 / sampleRate_;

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
