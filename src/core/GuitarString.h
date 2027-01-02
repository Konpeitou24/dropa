#pragma once
#include <array>

#include "Schedule.h"

// エレキギターの弦1本を、モードの足し合わせで作る。録音は使わない。
// 弦の減り方は Valette-Cuesta の式、拾う所はピックアップの位置と幅。
namespace dropa {

class GuitarString {
public:
    static constexpr int kStrings = 6;

    // string は 0(6弦)〜5(1弦)。fret は開放弦からの半音の数。velocity は 0〜1
    // style は guitar::Style のビット
    void start(int string, int fret, double velocity, double rate, int style = 0);
    void slide(int from) { slide_ = from; }  // from 半音ずれた所から滑り込む
    void stop() { if (fade_ == 0.0f) fade_ = fadeStep_; }  // 同じ弦の次の音や、音の終わりで止める
    float next(bool held);
    void bend(double semitones);  // 押し上げた高さ。鳴っている間に何度でも変えられる
    void technique(int technique, const GuitarTiming& timing = {}) { technique_ = technique; timing_ = timing; }  // 奏法(Note::technique)。next が時間に沿って曲げる
    static double curve(int technique, double seconds, const GuitarTiming& timing = {});  // 弾いてからの高さ(半音)
    bool done() const { return level_ <= 0.0f || age_ > length_; }

private:
    static constexpr int kModes = 96;
    struct Mode { float q = 0, p = 0, c = 0, s = 0, gain = 0, hit = 0; };  // hit は弾いた瞬間だけ足す分
    std::array<Mode, kModes> modes_{};
    std::array<float, kModes> turn_{}, decay_{};  // 曲げる前の1サンプルの角度と減り方
    int count_ = 0, age_ = 0, length_ = 0, technique_ = 0, slide_ = 0;
    double rate_ = 48000.0;
    GuitarTiming timing_{};
    float level_ = 0.0f, fade_ = 0.0f, fadeStep_ = 0.0f;
    float attack_ = 0.0f, attackStep_ = 0.0f;  // 弾いた瞬間の分の残り
    // ピックアップのコイルとケーブルの共振と、その先の高い側の落ち
    struct Lowpass {
        float b0 = 0, b1 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        void set(double hz, double q, double rate);
        float next(float v);
    };
    Lowpass pickup_{}, speaker_{};
};

}  // namespace dropa
