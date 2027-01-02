#pragma once
#include "PianoString.h"

// 1つの鍵。1個のハンマーが 2〜3 本の弦を打ち、弦どうしは駒を通してつながる(Weinreich)。
// わずかな音程と当たりのずれで、うねりと2段の減衰が出る。
namespace dropa {

class PianoNote {
public:
    PianoNote(const PianoStringSpec& spec, double sampleRate, const PianoMobility& mobility);
    void strike(double speed);  // ハンマーの速さ m/s
    // 駒を押す横の力と、縦の力が引く分(N)。合わせ方は響板の段階で決めるので分けて出す。
    void render(float* bridge, float* longitudinal, int frames);
    double contactSeconds() const { return contact_; }
    const PianoString& string(int index) const { return strings_[index]; }

private:
    static constexpr int kOversample = 16;
    void couple(double seconds);

    std::vector<PianoString> strings_;
    std::vector<double> pressed_;  // 直前の 縮み^p(戻りの損失に使う)
    std::vector<double> felt_;  // 弦ごとのフェルトの硬さ(当たりは完全にはそろわない)
    PianoStringSpec spec_;
    double sample_;
    double hammer_ = 0, speed_ = 0, contact_ = 0;
    bool striking_ = false;
};

}  // namespace dropa
