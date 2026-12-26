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
        const double hz = hz_ * (1.0 + 1.5 * std::exp(-age / 0.008) + 0.03 * std::exp(-age / 0.25));
        const double w = 6.283185307179586 * hz / rate_;
        const double c = std::cos(w), s = std::sin(w), re = re_;
        re_ = (re * c - im_ * s) * keep_;
        im_ = (re * s + im_ * c) * keep_;
        if (!held || cut_) gate_ *= std::exp(-1.0 / ((cut_ ? kCut : kRelease) * rate_));
        // 軽くひずませて倍音を足す(小さいスピーカーでも音の高さが分かる)
        return static_cast<float>(std::tanh(kDrive * im_) / std::tanh(kDrive) * gate_);
    }
    void cut() { cut_ = true; }  // 同じトラックの次の音が始まった
    bool done() const { return gate_ * std::sqrt(re_ * re_ + im_ * im_) < 0.001; }

private:
    static constexpr double kDecay = 1.6, kRelease = 0.035, kCut = 0.006, kDrive = 1.8;
    double hz_ = 55.0, rate_ = 48000.0, keep_ = 1.0, re_ = 1.0, im_ = 0.0, gate_ = 1.0;
    long long count_ = 0;
    bool cut_ = false;
};

}  // namespace dropa
