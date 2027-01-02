#pragma once
// 下の段。かける前の音に、トランス、サチュレーション、押し出しを足す。全部 0 なら何も変えない
#include <algorithm>
#include <cmath>

namespace dropa::fx::comp76 {

class Colour {
public:
    void prepare(double rate) {
        low_ = 1.0 - std::exp(-2.0 * 3.14159265358979 * 140.0 / rate);
        top_ = 1.0 - std::exp(-2.0 * 3.14159265358979 * 14000.0 / rate);
        up_ = 1.0 - std::exp(-1.0 / (0.004 * rate));
        down_ = 1.0 - std::exp(-1.0 / (0.09 * rate));
        reset();
    }
    void reset() {
        env_ = 0;
        for (int c = 0; c < 2; ++c) bass_[c] = soft_[c] = 0;
    }
    // 1サンプル分。x の channels 個を書き換える。t、s、p は 0〜1
    void run(double* x, int channels, double t, double s, double p) {
        double peak = 0;
        for (int c = 0; c < channels; ++c) {
            // トランス: 低い所ほど丸く歪み、少し太くなって、一番上は角が取れる
            bass_[c] += (x[c] - bass_[c]) * low_;
            const double drive = 1.0 + 5.0 * t, round = std::tanh(drive * bass_[c]) / drive;
            double v = x[c] + t * (round - bass_[c]) + 0.22 * t * round;
            soft_[c] += (v - soft_[c]) * top_;
            v += 0.4 * t * (soft_[c] - v);
            // サチュレーション: 片寄らせた丸め。偶数の倍音も出る
            if (s > 0) {
                const double hot = 1.0 + 7.0 * s, bias = 0.25;
                const double bent = (std::tanh(hot * v + bias) - std::tanh(bias)) / (std::pow(hot, 0.7) * (1.0 - 0.06));
                v += std::min(1.0, s * 4.0) * (bent - v);
            }
            x[c] = v;
            peak = (std::max)(peak, std::abs(v));
        }
        // 押し出し: 小さい所を持ち上げて大きい所を抑え、密度を上げる(-18dBFS が変わらない点)
        env_ += (peak - env_) * (peak > env_ ? up_ : down_);
        if (p <= 0) return;
        const double ratio = (std::max)(env_, 0.008) / 0.126;
        const double gain = std::pow(ratio, -0.6 * p);
        for (int c = 0; c < channels; ++c) x[c] *= gain;
    }

private:
    double low_ = 0, top_ = 0, up_ = 0, down_ = 0, env_ = 0, bass_[2] = {}, soft_[2] = {};
};

}  // namespace dropa::fx::comp76
