#pragma once
#include <functional>
#include <vector>

// ピアノの弦1本。横の振動は硬い弦のモード展開、縦の振動は横の傾きの2乗が起こす
// (Bank と Sujbert の式)。定数は公開された値だけを使う(録音は使わない)。
namespace dropa {

struct PianoStringSpec {
    double f0;            // 硬さが無い時の基音 Hz
    double length;        // m
    double mass;          // 弦の質量 kg
    double stiffness;     // κ (m^2/s)
    double lossConstant;  // b1 (1/s)
    double lossSquare;    // b2 (m^2/s)
    double strike;        // 打つ位置(端からの割合)
    double hammerMass;    // 弦1本あたりのハンマーの質量 kg
    double feltStiffness; // K (N/m^p)
    double feltExponent;  // p
    int strings;          // 1音の弦の本数
    double feltLoss = 0;  // フェルトの戻りの損失 R/K (s)。速く押すほど硬くなる
};

// 横の振動の1モード。q は変位、v は速度を角周波数で割った値。
struct PianoMode {
    double a, b;      // 打っている間の細かい1刻みの回転(弦の中で失う分を含む)
    double c, d;      // 離れた後の、出力1サンプル分の回転
    double q, v;
    double kick;      // 単位の力を1刻み与えた時に v へ足す量
    double shape;     // 打つ位置でのモードの形
    double bridge;    // 駒の力への重み
    double slope;     // 波数 kπ/L
    double frequency; // Hz
    double bridgeLoss;// 同じ向きに揺れた時だけ駒へ逃げる速さ (1/s)
};

// 周波数ごとの駒の動きやすさ Re Y (s/kg)。響板から渡す。
using PianoMobility = std::function<double(double hz)>;

class PianoString {
public:
    PianoString(const PianoStringSpec& spec, double sampleRate, int oversample, double cents,
                const PianoMobility& mobility);
    double displacement() const;  // 打つ位置の弦の変位
    double step(double force);    // 細かい1刻み。駒を押す横の力(N)
    double advance();             // 力が無い時の1サンプル
    double longitudinal();        // 1サンプルに1回呼ぶ。縦の力が駒を引く分(N)
    std::vector<PianoMode>& modes() { return modes_; }
    const std::vector<PianoMode>& modes() const { return modes_; }
    double longitudinalFrequency() const { return longitudinalF0_; }
    double inharmonicity() const { return inharmonicity_; }

private:
    struct Long {
        double a, b;          // 1サンプル分の回転
        double u = 0, v = 0;  // 静かな釣り合いからのずれ
        double rest = 0;      // 前の釣り合いの位置
        double compliance;    // 力を釣り合いの位置に直す
        double force;         // 傾きの積の和を力に直す
        double bridge;
        int pairs;            // 番号の差が n の組のうち、出力の帯域に入る数
    };
    std::vector<PianoMode> modes_;
    std::vector<Long> long_;
    std::vector<double> slopes_;
    double axial_ = 0, longitudinalF0_ = 0, inharmonicity_ = 0, limit_ = 0;
};

}  // namespace dropa
