#pragma once
// 下の段。かける前の音に、トランス、サチュレーション、押し出しを足す。全部 0 なら何も変えない
#include <algorithm>
#include <cmath>

namespace dropa::fx::comp76 {

class Colour {
public:
    void prepare(double rate) {
        const auto pole = [rate](double hz) { return 1.0 - std::exp(-2.0 * 3.14159265358979 * hz / rate); };
        const auto time = [rate](double seconds) { return 1.0 - std::exp(-1.0 / (seconds * rate)); };
        low_ = pole(140.0);
        dc_ = pole(20.0);
        air_ = pole(6000.0);
        top_ = pole(12000.0);
        split_[0] = pole(150.0);
        split_[1] = pole(2500.0);
        static constexpr double kUp[3] = {0.010, 0.004, 0.001}, kDown[3] = {0.12, 0.09, 0.06};
        for (int b = 0; b < 3; ++b) up_[b] = time(kUp[b]), down_[b] = time(kDown[b]);
        reset();
    }
    void reset() {
        for (double& e : env_) e = 0;
        for (Side& side : side_) side = {};
    }
    // 1サンプル分。x の channels 個を書き換える。t、s、p は 0〜1
    void run(double* x, int channels, double t, double s, double p) {
        double band[2][3] = {}, peak[3] = {};
        for (int c = 0; c < channels; ++c) {
            Side& a = side_[c];
            // トランス: 低い所を太くして倍音を足し(小さいスピーカーでも聞こえる)、上に少し空気を足す
            a.bass += (x[c] - a.bass) * low_;
            const double odd = std::tanh(4.0 * a.bass) / 4.0 - a.bass;
            a.mean += (a.bass * a.bass - a.mean) * dc_;
            const double even = a.bass * a.bass - a.mean;
            a.air += (x[c] - a.air) * air_;
            double v = x[c] + t * (0.45 * a.bass + 1.2 * odd + 1.1 * even + 0.45 * (x[c] - a.air));
            // サチュレーション: テープ風の丸め。-18dBFS の大きさは変えず、山を丸めて上を少し柔らかくする
            if (s > 0) {
                const double hot = 1.0 + 5.0 * s, bias = 0.12, rest = std::tanh(bias);
                const double level = 0.126 * hot / (std::tanh(hot * 0.126 + bias) - rest);
                const double bent = (std::tanh(hot * v + bias) - rest) * level / hot;
                v += (std::min)(1.0, s * 4.0) * (bent - v);
            }
            a.soft += (v - a.soft) * top_;
            v += 0.35 * s * (a.soft - v);
            x[c] = v;
            // 押し出しのための3つの帯域。足すと元の音に戻る
            a.low[0] += (v - a.low[0]) * split_[0];
            a.low[1] += (a.low[0] - a.low[1]) * split_[0];
            a.mid[0] += (v - a.mid[0]) * split_[1];
            a.mid[1] += (a.mid[0] - a.mid[1]) * split_[1];
            band[c][0] = a.low[1];
            band[c][1] = a.mid[1] - a.low[1];
            band[c][2] = v - a.mid[1];
            for (int b = 0; b < 3; ++b) peak[b] = (std::max)(peak[b], std::abs(band[c][b]));
        }
        for (int b = 0; b < 3; ++b) env_[b] += (peak[b] - env_[b]) * (peak[b] > env_[b] ? up_[b] : down_[b]);
        if (p <= 0) return;
        // 押し出し: 帯域ごとに、小さい所を持ち上げて大きい所を抑える
        static constexpr double kEven[3] = {0.20, 0.08, 0.035};
        double gain[3];
        for (int b = 0; b < 3; ++b) gain[b] = std::pow((std::max)(env_[b], kEven[b] * 0.1) / kEven[b], -0.55 * p);
        for (int c = 0; c < channels; ++c) x[c] = band[c][0] * gain[0] + band[c][1] * gain[1] + band[c][2] * gain[2];
    }

private:
    struct Side {
        double bass = 0, mean = 0, air = 0, soft = 0, low[2] = {}, mid[2] = {};
    };
    double low_ = 0, dc_ = 0, air_ = 0, top_ = 0, split_[2] = {}, up_[3] = {}, down_[3] = {}, env_[3] = {};
    Side side_[2];
};

}  // namespace dropa::fx::comp76
