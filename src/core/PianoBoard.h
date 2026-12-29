#pragma once
#include <vector>

// 響板。公開された測定値(Ege と Boutillon、アップライト: 質量 9 kg、損失 2%、
// 19.5 Hz に1つの共振)を持つ板のモードで作る。録音の応答は使わない。
namespace dropa {

class PianoBoard {
public:
    // 板の上の1点(0〜1)。駒の位置にも、音を拾う位置にも使う。
    struct Point { std::vector<double> shape; };

    explicit PianoBoard(double sampleRate);
    Point point(double x, double y) const;
    double mobility(const Point& at, double hz) const;  // 駒の点の動きやすさ Re Y (s/kg)
    void listen(const Point& left, const Point& right);
    void drive(const Point& bridge, double force);  // この1サンプルに駒へかかる力(N)
    void tick(float& left, float& right);           // 1サンプル進めて、左右の音を出す
    int modes() const { return static_cast<int>(modes_.size()); }

private:
    struct Mode {
        int m, n;
        double omega, sigma, a, b;
        double q = 0, v = 0, force = 0;  // q は変位×角周波数、v は速度
        double left = 0, right = 0;      // 音への重み
    };
    std::vector<Mode> modes_;
    double dt_;
};

}  // namespace dropa
