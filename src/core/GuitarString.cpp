#include "GuitarString.h"

#include <algorithm>
#include <cmath>

#include "GuitarPlay.h"

namespace dropa {
namespace {
constexpr double kPi = 3.141592653589793;
constexpr double kScale = 0.648;      // 弦長 m(25.5 インチ)
constexpr double kYoung = 2.0e11;     // 鋼
constexpr double kSteel = 7850.0;
constexpr double kWound = 0.9;        // 巻弦の重さ ÷ 同じ外径の鋼の棒(仮の値)
constexpr double kAirViscosity = 1.8e-5, kAirDensity = 1.2;
constexpr double kViscoelastic = 4.5e-3, kThermal = 2.03e-4;  // Issanchou ら 2017
constexpr double kPickup = 0.07;      // 駒からピックアップまで m
constexpr double kAperture = 0.025;   // ピックアップが拾う幅 m(仮の値)
constexpr double kPluckAt = 0.07;     // 駒からピックまで m
constexpr double kPickWidth = 0.001;  // ピックが触れる幅 m
constexpr double kInch = 0.0254;
constexpr double kOut = 0.042;        // 内蔵の他の音とそろえる倍率

// 指弾き(聴き比べて選んだ値。実物の録音とはまだ比べていない)
constexpr double kFingerAt = 0.135, kFingerWidth = 0.011;  // 弾く位置と指の腹の幅 m
constexpr double kFingerRelease = 0.00035;                 // 弦が指を離れるのにかかる時間 s
constexpr double kTipWidth = 0.005, kTipAmount = 0.12;     // 弾いた瞬間だけ混ぜる、細い先で弾いた音
constexpr double kTipDecay = 0.022;                        // それが引く時間 s
constexpr double kFingerGain = 1.66;                       // こもる分の音量を戻す

double sinc(double x) { return std::fabs(x) < 1e-9 ? 1.0 : std::sin(x) / x; }
}

void GuitarString::Lowpass::set(double hz, double q, double rate) {
    const double w = 2 * kPi * hz / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + alpha;
    b0 = static_cast<float>((1 - c) / 2 / a0);
    b1 = static_cast<float>((1 - c) / a0);
    a1 = static_cast<float>(-2 * c / a0);
    a2 = static_cast<float>((1 - alpha) / a0);
}

float GuitarString::Lowpass::next(float v) {
    const float y = b0 * v + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = v; y2 = y1; y1 = y;
    return y;
}

void GuitarString::start(int string, int fret, double velocity, double rate, int style) {
    static const double openHz[kStrings] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
    static const double gauge[kStrings] = {0.046, 0.036, 0.026, 0.017, 0.013, 0.010};  // 10-46
    *this = GuitarString{};
    string = std::clamp(string, 0, kStrings - 1);
    const double d = gauge[string] * kInch;
    const bool wound = string < 3;
    const double core = wound ? d * 0.4 : d;  // 巻弦の芯の径は仮の値
    const double mass = kSteel * kPi * d * d / 4 * (wound ? kWound : 1.0);  // kg/m
    const double wave = 2 * kScale * openHz[string];  // 押さえても波の速さは同じ
    const double length = kScale * std::pow(2.0, -fret / 12.0);
    const double stiffness2 = kYoung * kPi * std::pow(core, 4) / 64 / mass;  // κ^2
    // 弾き方ごとの違い(指の腹の幅や抑える強さは仮の値。実物の音とはまだ比べていない)
    const bool finger = style & guitar::Finger, hammer = style & guitar::Hammered;
    const double pluckAt = finger ? kFingerAt : kPluckAt, touch = finger ? kFingerWidth : hammer ? 0.02 : kPickWidth;
    const double release = finger ? kFingerRelease : 0.0, loud = finger ? kFingerGain : 1.0;
    const double height = 0.002 * velocity * (hammer ? 0.6 : 1.0);  // 弾く前に引っぱる量 m
    const double beta = std::clamp(pluckAt / length, 0.02, 0.5);
    // 手で抑える分の減り方(1秒あたり)。ミュートはほぼ音程が残らず、ブリッジミュートは高い倍音から消える
    const double held = style & guitar::Muted ? 60.0 : style & guitar::Bridged ? 9.0 : 0.0;
    const double top = style & guitar::Muted ? 0.02 : style & guitar::Bridged ? 0.008 : 0.0;

    for (int k = 1; k <= kModes; ++k) {
        const double b = k * kPi / length;
        const double omega = std::sqrt(wave * wave * b * b + stiffness2 * std::pow(b, 4));
        const double hz = omega / (2 * kPi);
        if (hz >= std::min(12000.0, rate * 0.45)) break;
        const double pulled = 2 * height * std::sin(k * kPi * beta) / (k * k * kPi * kPi * beta * (1 - beta));
        const double shape = pulled * sinc(b * touch / 2) / std::sqrt(1 + std::pow(omega * release, 2));
        const double tip = finger ? kTipAmount * (pulled * sinc(b * kTipWidth / 2) - shape) : 0.0;
        const double heard = std::sin(b * kPickup) * sinc(b * kAperture / 2);
        const double air = kPi / mass * (kAirViscosity + d * std::sqrt(kPi * kAirViscosity * kAirDensity * hz));
        const double bend = 4 * std::pow(kPi * hz, 3) * stiffness2 * kViscoelastic / std::pow(wave, 4);
        if ((style & guitar::Harmonic) && k % 2) continue;  // 12フレットに触れると、偶数の倍音だけ残る
        const double decay = std::exp(-(air + bend + kPi * hz * kThermal + held + top * hz) / rate);
        // 変位 q = A cos(ωt)、出すのはその速さ
        turn_[count_] = static_cast<float>(omega / rate);
        decay_[count_] = static_cast<float>(decay);
        modes_[count_++] = {1.0f, 0.0f, static_cast<float>(decay * std::cos(omega / rate)),
                            static_cast<float>(decay * std::sin(omega / rate)), static_cast<float>(-omega * heard * kOut * loud * shape),
                            static_cast<float>(-omega * heard * kOut * loud * tip)};
    }
    rate_ = rate;
    attack_ = finger ? 1.0f : 0.0f;
    attackStep_ = static_cast<float>(std::exp(-1.0 / (kTipDecay * rate)));
    pickup_.set(4000, 2.0, rate);
    speaker_.set(6000, 0.7, rate);  // アンプのスピーカーの高い側の落ち(仮)
    level_ = 1.0f;
    fadeStep_ = static_cast<float>(1.0 / (0.012 * rate));
    length_ = static_cast<int>(12 * rate);
}

// GuitarSet で測った形(Guitar検証.md): 64ms 後に上げ始め、半音なら 139ms で上がりきる(半分は 37% の所)。
// 少し行き過ぎて戻る。ビブラートは 5Hz・±22 セントで、戻す向きに揺れながら深くなる
double GuitarString::curve(int technique, double t, const GuitarTiming& timing) {
    const int kind = technique & 3;
    const double width = kind == 1 ? 1.0 : kind ? 2.0 : 0.0;
    const double time = kind == 1 ? 0.139 : 0.17;
    const double from = kind == 3 ? std::max(0.4, static_cast<double>(timing.releaseAt)) : timing.bendAt + 0.064;  // 戻しは、上げた音を聴かせてから
    const double x = std::clamp((t - from) / time, 0.0, 1.0), y = std::pow(x, 0.7), moved = y * y * (3 - 2 * y);
    double semitones = kind == 3 ? width * (1 - moved) : width * moved;
    if (kind == 1 || kind == 2) semitones += 0.06 * std::exp(-std::pow((t - from - time - 0.02) / 0.05, 2));
    if (kind != 3 && timing.releaseAt >= 0) {  // 曲げた音を、途中から戻す
        const double back = std::clamp((t - timing.releaseAt) / time, 0.0, 1.0);
        semitones *= 1 - back * back * (3 - 2 * back);
    }
    const double wave = std::max(kind ? from + time + 0.2 : 0.25, static_cast<double>(timing.vibratoFrom));
    if ((technique & 4) && t > wave) {
        const double ending = std::clamp(1.0 - (t - timing.vibratoTo) / 0.08, 0.0, 1.0);  // 指定の終わりで収める
        const double depth = ending * 0.22 * std::min(1.0, (t - wave) / 0.4) * (1 - std::cos(2 * kPi * 5.0 * (t - wave)));
        semitones += kind == 1 || kind == 2 ? -depth : depth;  // 曲げていない弦は、上にしか揺らせない
    }
    return semitones;
}

void GuitarString::bend(double semitones) {
    const float ratio = static_cast<float>(std::pow(2.0, semitones / 12.0));
    for (int i = 0; i < count_; ++i) {
        modes_[i].c = decay_[i] * std::cos(turn_[i] * ratio);
        modes_[i].s = decay_[i] * std::sin(turn_[i] * ratio);
    }
}

float GuitarString::next(bool held) {
    if (!held) stop();
    if ((technique_ || slide_) && age_ % 32 == 0) {
        const double t = age_ / rate_;
        bend(curve(technique_, t, timing_) + slide_ * (std::max)(0.0, 1.0 - t / 0.09));  // 90ms で滑り込む
    }
    float sum = 0.0f, hit = 0.0f;
    for (int i = 0; i < count_; ++i) {
        Mode& m = modes_[i];
        sum += m.gain * m.p;
        hit += m.hit * m.p;
        const float q = m.c * m.q - m.s * m.p;
        m.p = m.s * m.q + m.c * m.p;
        m.q = q;
    }
    ++age_;
    sum += hit * attack_;
    attack_ *= attackStep_;
    if (attack_ < 1e-6f) attack_ = 0.0f;  // 小さくなりすぎた値は計算が遅くなる
    const float out = speaker_.next(pickup_.next(sum)) * level_;
    level_ -= fade_;
    return out;
}

}  // namespace dropa
