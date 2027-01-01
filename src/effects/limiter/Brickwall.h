#pragma once
// 2段のリミッター。1段目が音量を下げ、2段目は1段目の出力をもう一度測って、
// 音量の変化で生まれた残りのサンプル間の山だけを短い先読みで抑える
#include "Limiter.h"

namespace dropa {

class Brickwall {
public:
    void prepare(double sampleRate) {
        main_.prepare(sampleRate);
        guard_.prepare(sampleRate, 0.001);
    }
    static constexpr float kTruePeakMargin = 0.97163f;  // True Peak の時は 0.25dB 余裕を持つ

    void reset() {
        main_.reset();
        guard_.reset();
    }
    int latency() const { return main_.latency() + guard_.latency(); }

    float process(float* frame, int channels, float ceiling, double releaseMs, bool useTruePeak, bool bypass, bool autoRelease = false) {
        const float limit = useTruePeak ? ceiling * kTruePeakMargin : ceiling;
        const float first = main_.process(frame, channels, limit, releaseMs, useTruePeak, bypass, autoRelease);
        const float second = guard_.process(frame, channels, limit, releaseMs, useTruePeak, bypass, autoRelease);
        return first * second;
    }

private:
    Limiter main_, guard_;
};

}  // namespace dropa
