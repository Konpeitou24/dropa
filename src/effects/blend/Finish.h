#pragma once
// 最後の仕上げ: 直流を抜き、AUTO ならかける前と同じ大きさに合わせる(1サンプルずつ)
#include <algorithm>
#include <cmath>

namespace dropa::fx::blend {

class Finish {
public:
    void prepare(double rate) {
        block_ = std::exp(-2.0 * 3.14159265358979 * 5.0 / rate);
        slow_ = 1.0 - std::exp(-1.0 / (0.4 * rate));
        glide_ = 1.0 - std::exp(-1.0 / (0.3 * rate));
        reset();
    }
    void reset() {
        in_ = out_ = 0;
        match_ = 1;
        for (int c = 0; c < 2; ++c) last_[c] = held_[c] = 0;
    }
    // wet を書き換える。dry はかける前の音
    void run(double* wet, const float* dry, int channels, bool match) {
        double heard = 0, source = 0;
        for (int c = 0; c < channels; ++c) {
            held_[c] = wet[c] - last_[c] + block_ * held_[c];
            last_[c] = wet[c];
            wet[c] = held_[c];
            heard += wet[c] * wet[c];
            source += static_cast<double>(dry[c]) * dry[c];
        }
        // 無音の間は測り直さない(次の音で急に大きくしない)
        if (source > 2e-5 * channels) {
            in_ += (source - in_) * slow_;
            out_ += (heard - out_) * slow_;
        }
        const double want = match && out_ > 1e-9 ? std::clamp(std::sqrt(in_ / out_), 0.063, 16.0) : 1.0;
        match_ += (want - match_) * glide_;
        for (int c = 0; c < channels; ++c) wet[c] *= match_;
    }

private:
    double block_ = 0, slow_ = 0, glide_ = 0, in_ = 0, out_ = 0, match_ = 1, last_[2] = {}, held_[2] = {};
};

}  // namespace dropa::fx::blend
