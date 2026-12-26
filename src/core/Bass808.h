#pragma once
#include <array>
#include <cmath>

namespace dropa {

// 音源のつまみ。どれも 0〜1。並びは 余韻・しなり・アタック・歪み・明るさ
using Bass808Knobs = std::array<double, 5>;
inline constexpr Bass808Knobs kBass808Knobs{0.7759, 0.4333, 0.44, 0.4182, 0.6941};  // 初期の位置

// 808ベース: TR-808 のキックの回路(bridged-T の共振回路)をまねた音源。
// 短いパルスで叩いた共振が、自分で減衰しながら鳴る。叩いた直後は周波数が高く、すぐ音の高さへ下がる
class Bass808 {
public:
    void start(double hz, double rate, const Bass808Knobs& knobs = kBass808Knobs) {
        *this = Bass808{};
        punch_ = 3.0 * knobs[1];
        click_ = 0.5 * knobs[2];
        drive_ = 0.5 + 5.5 * knobs[3];
        tone_ = 400.0 * std::pow(20.0, knobs[4]);
        // 歪みを変えても、大きさはそろえる
        level_ = 0.91 * std::tanh(drive_) / (std::tanh(drive_ * kBias) + 1.0);
        hz_ = hz;
        rate_ = rate;
        keep_ = std::exp(-1.0 / (0.2 * std::pow(30.0, knobs[0]) * rate));
    }
    // held: 鍵を押さえている間。離すと短く消える
    float next(bool held) {
        const double age = static_cast<double>(count_++) / rate_;
        const double hz = hz_ * (1.0 + punch_ * std::exp(-age / 0.014) + 0.02 * std::exp(-age / 0.3));
        const double w = kTau * hz / rate_;
        const double c = std::cos(w), s = std::sin(w), re = re_;
        re_ = (re * c - im_ * s) * keep_;
        im_ = (re * s + im_ * c) * keep_;
        if (!held || cut_) gate_ *= std::exp(-1.0 / ((cut_ ? kCut : kRelease) * rate_));
        // 上下で曲がり方の違うひずみ(偶数の倍音も出て、太く聞こえる)。音が小さくなるほど素直な波に戻る
        const double driven = (std::tanh(drive_ * (im_ + kBias)) - std::tanh(drive_ * kBias)) / std::tanh(drive_);
        // 叩いた瞬間の「コツッ」。共振を叩くパルスが少しだけ漏れる分
        const double click = click_ * std::sin(kTau * 1400.0 * age) * std::exp(-age / 0.0016);
        smooth_ += (driven + click - smooth_) * (1.0 - std::exp(-kTau * tone_ / rate_));  // 耳に痛い高い所は丸める
        const double out = smooth_ - in_ + (1.0 - kTau * 12.0 / rate_) * out_;  // ひずみで出る直流を取り除く
        in_ = smooth_;
        out_ = out;
        const double edge = age < 0.0015 ? age / 0.0015 : 1.0;
        return static_cast<float>(std::fmax(-1.0, std::fmin(1.0, out * level_ * gate_ * edge)));
    }
    void cut() { cut_ = true; }  // 同じトラックの次の音が始まった
    bool done() const { return gate_ * std::sqrt(re_ * re_ + im_ * im_) < 0.001; }

private:
    static constexpr double kRelease = 0.045, kCut = 0.006, kBias = 0.16;
    static constexpr double kTau = 6.283185307179586;
    double hz_ = 55.0, rate_ = 48000.0, keep_ = 1.0, re_ = 1.0, im_ = 0.0, gate_ = 1.0;
    double punch_ = 1.3, click_ = 0.22, drive_ = 2.8, tone_ = 3200.0, level_ = 0.64;
    double smooth_ = 0.0, in_ = 0.0, out_ = 0.0;
    long long count_ = 0;
    bool cut_ = false;
};

}  // namespace dropa
