#pragma once
#include <cmath>

namespace dropa {

// 808ベース: TR-808 のキックの回路(bridged-T の共振回路)をまねた音源。
// 短いパルスで叩いた共振が、自分で減衰しながら鳴る。叩いた直後は周波数が高く、すぐ音の高さへ下がる
class Bass808 {
public:
    void start(double hz, double rate) {
        *this = Bass808{};
        hz_ = hz;
        rate_ = rate;
        keep_ = std::exp(-1.0 / (kDecay * rate));
    }
    // held: 鍵を押さえている間。離すと短く消える
    float next(bool held) {
        const double age = static_cast<double>(count_++) / rate_;
        const double hz = hz_ * (1.0 + 1.3 * std::exp(-age / 0.014) + 0.02 * std::exp(-age / 0.3));
        const double w = kTau * hz / rate_;
        const double c = std::cos(w), s = std::sin(w), re = re_;
        re_ = (re * c - im_ * s) * keep_;
        im_ = (re * s + im_ * c) * keep_;
        if (!held || cut_) gate_ *= std::exp(-1.0 / ((cut_ ? kCut : kRelease) * rate_));
        // 上下で曲がり方の違うひずみ(偶数の倍音も出て、太く聞こえる)。音が小さくなるほど素直な波に戻る
        const double driven = (std::tanh(kDrive * (im_ + kBias)) - std::tanh(kDrive * kBias)) / std::tanh(kDrive);
        // 叩いた瞬間の「コツッ」。共振を叩くパルスが少しだけ漏れる分
        const double click = 0.22 * std::sin(kTau * 1400.0 * age) * std::exp(-age / 0.0016);
        smooth_ += (driven + click - smooth_) * (1.0 - std::exp(-kTau * 3200.0 / rate_));  // 耳に痛い高い所は丸める
        const double out = smooth_ - in_ + (1.0 - kTau * 12.0 / rate_) * out_;  // ひずみで出る直流を取り除く
        in_ = smooth_;
        out_ = out;
        const double edge = age < 0.0015 ? age / 0.0015 : 1.0;
        return static_cast<float>(std::fmax(-1.0, std::fmin(1.0, out * kLevel * gate_ * edge)));
    }
    void cut() { cut_ = true; }  // 同じトラックの次の音が始まった
    bool done() const { return gate_ * std::sqrt(re_ * re_ + im_ * im_) < 0.001; }

private:
    static constexpr double kDecay = 2.8, kRelease = 0.045, kCut = 0.006, kDrive = 2.8, kBias = 0.16, kLevel = 0.64;
    static constexpr double kTau = 6.283185307179586;
    double hz_ = 55.0, rate_ = 48000.0, keep_ = 1.0, re_ = 1.0, im_ = 0.0, gate_ = 1.0;
    double smooth_ = 0.0, in_ = 0.0, out_ = 0.0;
    long long count_ = 0;
    bool cut_ = false;
};

}  // namespace dropa
