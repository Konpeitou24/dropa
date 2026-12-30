#pragma once
#include <atomic>

namespace dropa {

// 再生位置を進めながら、拍の頭にクリック音を書き込む(4/4拍子)。
// OS に依存しないので、そのままテストできる。
class Metronome {
public:
    static constexpr int kBeatsPerBar = 4;

    void start(double sampleRate, double from = 0.0);  // from 拍目から
    void render(float* interleaved, int frames, int channels);
    void jump(double to);  // 鳴っているクリックは切らずに、位置だけ移す

    void setBpm(double bpm) { bpm_ = bpm; }                  // 再生中でも変えられる
    double bpm() const { return bpm_; }
    void setClickEnabled(bool enabled) { click_ = enabled; }
    long long beat() const { return beat_; }                 // 今の拍(0始まり)
    double position() const { return position_; }            // 次に作る音の位置(拍)
    double now() const { return now_; }                     // 同じ位置を、別の手から読む時
    float nextSample();                                      // 1サンプル進める

private:

    std::atomic<double> bpm_{120.0};
    std::atomic<bool> click_{true};
    std::atomic<long long> beat_{0};
    std::atomic<double> now_{0.0};

    double sampleRate_ = 48000.0;
    double position_ = 0.0;  // 拍数
    long long nextBeat_ = 0;
    int age_ = -1;           // クリックを鳴らし始めてからのサンプル数。-1 は無音
    double frequency_ = 0.0;
    double level_ = 0.0;
};

}  // namespace dropa
