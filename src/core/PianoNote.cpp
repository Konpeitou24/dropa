#include "PianoNote.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {
// 弦ごとの音程のずれ(セント)と当たりの強さ。整調の良いピアノにある程度の小さな差(仮の値)。
constexpr double kCents[3][3] = {{0, 0, 0}, {-0.45, 0.45, 0}, {-0.6, 0.1, 0.5}};
constexpr double kFelt[3][3] = {{1, 1, 1}, {0.94, 1.06, 1}, {0.93, 1.07, 1.0}};
}

PianoNote::PianoNote(const PianoStringSpec& spec, double sampleRate, const PianoMobility& mobility)
    : spec_(spec), sample_(1.0 / sampleRate) {
    const int count = std::clamp(spec.strings, 1, 3);
    spec_.strings = count;
    for (int s = 0; s < count; ++s) {
        strings_.emplace_back(spec_, sampleRate, kOversample, kCents[count - 1][s], mobility);
        felt_.push_back(spec.feltStiffness * kFelt[count - 1][s]);
        pressed_.push_back(0);
    }
}

void PianoNote::strike(double speed) {
    double at = 0;
    for (const PianoString& s : strings_) at += s.displacement();
    hammer_ = at / static_cast<double>(strings_.size());
    speed_ = speed;
    contact_ = 0;
    striking_ = true;
    std::fill(pressed_.begin(), pressed_.end(), 0.0);
}

// 同じ番号のモードが同じ向きに動くほど駒が動いて、速く減る。逆向きの分は残る。
void PianoNote::couple(double seconds) {
    if (strings_.size() < 2) {
        for (PianoMode& m : strings_[0].modes()) m.v -= 2 * m.bridgeLoss * seconds * m.v;
        return;
    }
    size_t count = strings_[0].modes().size();
    for (const PianoString& s : strings_) count = std::min(count, s.modes().size());
    for (size_t k = 0; k < count; ++k) {
        double sum = 0;
        for (const PianoString& s : strings_) sum += s.modes()[k].v;
        const double pull = 2 * strings_[0].modes()[k].bridgeLoss * seconds * sum;
        for (PianoString& s : strings_) s.modes()[k].v -= pull;
    }
}

void PianoNote::render(float* bridge, float* longitudinal, int frames) {
    const double dt = sample_ / kOversample;
    const double mass = spec_.hammerMass * static_cast<double>(strings_.size());
    for (int n = 0; n < frames; ++n) {
        double out = 0;
        if (!striking_) {
            for (PianoString& s : strings_) out += s.advance();
            couple(sample_);
        } else {
            for (int i = 0; i < kOversample; ++i) {
                double total = 0;
                bool touching = false;
                for (size_t s = 0; s < strings_.size(); ++s) {
                    double force = 0;
                    const double felt = striking_ ? hammer_ - strings_[s].displacement() : 0.0;
                    const double pressed = felt > 0 ? std::pow(felt, spec_.feltExponent) : 0.0;
                    if (felt > 0) {
                        // F = K d^p + R d(d^p)/dt (Chabassier ら)。引っ張る向きにはならない
                        const double rate = (pressed - pressed_[s]) / dt;
                        force = std::fmax(0.0, felt_[s] * (pressed + spec_.feltLoss * rate));
                        touching = true;
                    }
                    pressed_[s] = pressed;
                    total += force;
                    out += strings_[s].step(force) / kOversample;
                }
                if (striking_) {
                    if (touching) contact_ += dt;
                    else if (speed_ < 0) striking_ = false;  // 跳ね返って離れた
                    speed_ -= dt * total / mass;
                    hammer_ += dt * speed_;
                }
                couple(dt);
            }
        }
        double pull = 0;
        for (PianoString& s : strings_) pull += s.longitudinal();
        bridge[n] = static_cast<float>(out);
        longitudinal[n] = static_cast<float>(pull);
    }
}

}  // namespace dropa
