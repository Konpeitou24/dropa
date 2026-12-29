#pragma once
#include <vector>

// ピアノの弦1本と、それを打つハンマー。物理の式だけで動かす(録音は使わない)。
//   弦: 両端を支えた硬い弦のモード展開。ハンマー: 質量 + F = K d^p のフェルト(Chaigne と Askenfelt)。
// 出力は駒を押す力(N)。うねりと縦振動、響板はまだ持たない。
namespace dropa {

struct PianoStringSpec {
    double f0;            // 硬さが無い時の基音 Hz
    double length;        // m
    double mass;          // 弦の質量 kg
    double stiffness;     // κ (m^2/s)
    double lossConstant;  // b1 (1/s)
    double lossSquare;    // b2 (m^2/s)
    double strike;        // 打つ位置(端からの割合)
    double hammerMass;    // kg
    double feltStiffness; // K (N/m^p)
    double feltExponent;  // p
};

class PianoString {
public:
    PianoString(const PianoStringSpec& spec, double sampleRate);
    void strike(double speed);              // ハンマーの速さ m/s
    void render(float* bridge, int frames); // 駒を押す力を書き出す
    double contactSeconds() const { return contact_; }
    double inharmonicity() const { return inharmonicity_; }
    int modes() const { return static_cast<int>(modes_.size()); }

private:
    struct Mode {
        double a, b;      // 打っている間の細かい1刻みの回転(減衰を含む)
        double c, d;      // 離れた後の、出力1サンプル分の回転
        double q, v;      // 変位と、速度を角周波数で割った値
        double kick;      // 単位の力を1刻み与えた時に v へ足す量
        double shape;     // 打つ位置でのモードの形
        double bridge;    // 駒の力への重み
    };
    static constexpr int kOversample = 16;
    double step(double force);

    std::vector<Mode> modes_;
    PianoStringSpec spec_;
    double dt_;
    double hammer_ = 0, speed_ = 0, contact_ = 0, inharmonicity_ = 0;
    bool striking_ = false;
};

}  // namespace dropa
