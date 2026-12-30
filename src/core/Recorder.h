#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Take.h"

namespace dropa {

// 入力の音を、曲の位置にそろえて溜める。複数のスレッドから使う時は、外で守ること
// 曲の頭(until 拍)より前の分は、音が入っている所からだけ残す。無音なら落とす(前の録音を削らないため)
void trimLead(Take& take, double until, double bpm);

class Recorder {
public:
    static constexpr int kPeaksPerSecond = 20;  // 録音中に画面へ出す波形の細かさ
    static constexpr int kMaxSeconds = 600;

    // latency: 出力と入力の遅れの合計(サンプル)。その分を頭から捨てると、演奏した位置にそろう
    void begin(int rate, int channels, long long latency);
    // 出力1回分の間に届いた入力。sounding: 曲がこの回で鳴っている、position: この回の頭の拍
    void feed(const float* data, std::size_t values, bool sounding, double position);
    Progress progress();  // 前に呼んでから増えた分の波形も返す
    Take finish();

private:
    Take take_;
    std::vector<std::vector<float>> chunks_;  // 1秒ずつ。大きな入れ直しをしないため
    std::size_t size_ = 0, chunk_ = 1, peaked_ = 0;
    long long skip_ = 0;
};

}  // namespace dropa
