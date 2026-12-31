#include "Effects.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dropa {
namespace {

constexpr double kPi = 3.14159265358979323846;

// 壊れた値と、計算が極端に遅くなるほど小さい値は 0 にする
float clean(float v) { return std::isfinite(v) && std::abs(v) > 1e-15f ? v : 0.0f; }

double delayBeats(double value) {  // 16分, 8分, 付点8分, 4分, 付点4分, 2分
    constexpr double beats[] = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0};
    return beats[static_cast<int>(std::lround(std::clamp(value, 0.0, 1.0) * 5))];
}
double feedbackOf(double value) { return std::clamp(value, 0.0, 1.0) * 0.9; }

// 2次のフィルタ(RBJ の式)
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2]{}, z2[2]{};
    float run(float in, int side) noexcept {
        const double out = b0 * in + z1[side];
        z1[side] = b1 * in - a1 * out + z2[side];
        z2[side] = b2 * in - a2 * out;
        return static_cast<float>(out);
    }
    void set(double nb0, double nb1, double nb2, double a0, double na1, double na2) {
        b0 = nb0 / a0, b1 = nb1 / a0, b2 = nb2 / a0, a1 = na1 / a0, a2 = na2 / a0;
    }
    void peak(double rate, double hz, double db) {
        const double a = std::pow(10.0, db / 40), w = 2 * kPi * hz / rate, alpha = std::sin(w) / (2 * 0.9);
        set(1 + alpha * a, -2 * std::cos(w), 1 - alpha * a, 1 + alpha / a, -2 * std::cos(w), 1 - alpha / a);
    }
    void shelf(double rate, double hz, double db, bool high) {
        const double a = std::pow(10.0, db / 40), w = 2 * kPi * hz / rate, c = std::cos(w), s = high ? -1.0 : 1.0;
        const double k = 2 * std::sqrt(a) * std::sin(w) / std::sqrt(2.0);
        set(a * ((a + 1) - s * (a - 1) * c + k), s * 2 * a * ((a - 1) - s * (a + 1) * c), a * ((a + 1) - s * (a - 1) * c - k),
            (a + 1) + s * (a - 1) * c + k, s * -2 * ((a - 1) + s * (a + 1) * c), (a + 1) + s * (a - 1) * c - k);
    }
};

class Eq : public EffectUnit {
public:
    void prepare(double rate) override {
        rate_ = rate;
        low_ = mid_ = high_ = {};
        last_.fill(-1);
    }
    void process(const std::array<double, 4>& v, double, float* left, float* right, int frames) noexcept override {
        if (v != last_) {
            last_ = v;
            const auto db = [](double x) { return (x - 0.5) * 30.0; };
            low_.shelf(rate_, 120, db(v[0]), false);
            mid_.peak(rate_, (std::min)(200.0 * std::pow(40.0, v[3]), rate_ * 0.45), db(v[1]));
            high_.shelf(rate_, (std::min)(6000.0, rate_ * 0.45), db(v[2]), true);
        }
        for (int i = 0; i < frames; ++i) {
            left[i] = clean(high_.run(mid_.run(low_.run(clean(left[i]), 0), 0), 0));
            right[i] = clean(high_.run(mid_.run(low_.run(clean(right[i]), 1), 1), 1));
        }
    }

private:
    double rate_ = 48000;
    Biquad low_, mid_, high_;
    std::array<double, 4> last_{};
};

// 左右の大きい方を見て、左右を同じだけ下げる(定位が動かないように)
class Compressor : public EffectUnit {
public:
    void prepare(double rate) override {
        rate_ = rate;
        level_ = 0;
    }
    void process(const std::array<double, 4>& v, double, float* left, float* right, int frames) noexcept override {
        const double threshold = v[0] * 48 - 48, ratio = 1 + v[1] * v[1] * 19, makeup = v[3] * 24;
        const double attack = std::exp(-1.0 / (rate_ * (0.08 - v[2] * 0.079)));
        const double release = std::exp(-1.0 / (rate_ * (0.6 - v[2] * 0.57)));
        for (int i = 0; i < frames; ++i) {
            const float l = clean(left[i]), r = clean(right[i]);
            const double peak = (std::max)(std::abs(l), std::abs(r));
            level_ = peak + (level_ - peak) * (peak > level_ ? attack : release);
            const double over = 20 * std::log10(level_ + 1e-9) - threshold;
            const double db = makeup - (over > 0 ? over * (1 - 1 / ratio) : 0.0);
            const float gain = static_cast<float>(std::pow(10.0, db / 20));
            left[i] = l * gain;
            right[i] = r * gain;
        }
    }

private:
    double rate_ = 48000, level_ = 0;
};

class Delay : public EffectUnit {
public:
    void prepare(double rate) override {
        rate_ = rate;
        for (auto& line : line_) line.assign(static_cast<std::size_t>(rate * 6.1) + 2, 0.0f);  // 20 BPM の2分音符まで
        at_ = 0;
        length_ = 0;
        dark_[0] = dark_[1] = 0;
    }
    void process(const std::array<double, 4>& v, double bpm, float* left, float* right, int frames) noexcept override {
        const std::size_t size = line_[0].size();
        const double target = std::clamp(delayBeats(v[0]) * 60.0 / bpm * rate_, 1.0, static_cast<double>(size - 2));
        if (length_ <= 0) length_ = target;
        const float feedback = static_cast<float>(feedbackOf(v[1])), wet = static_cast<float>(v[2]);
        const bool bounce = v[3] >= 0.5;
        for (int i = 0; i < frames; ++i) {
            length_ += (target - length_) * 0.0005;  // 間隔を変えた時は、なめらかに寄せる
            double from = static_cast<double>(at_) - length_;
            if (from < 0) from += size;
            const std::size_t a = static_cast<std::size_t>(from), b = (a + 1) % size;
            const float t = static_cast<float>(from - a);
            const float outL = line_[0][a] + (line_[0][b] - line_[0][a]) * t;
            const float outR = line_[1][a] + (line_[1][b] - line_[1][a]) * t;
            const float l = clean(left[i]), r = clean(right[i]);
            dark_[0] += (outL - dark_[0]) * 0.6f;  // くり返すたびに、高い音が少し落ちる
            dark_[1] += (outR - dark_[1]) * 0.6f;
            if (bounce) {  // まとめて左に入れて、左右に跳ねる
                line_[0][at_] = clean((l + r) * 0.5f + dark_[1] * feedback);
                line_[1][at_] = clean(dark_[0]);
            } else {
                const float mono = clean((l + r) * 0.5f + (dark_[0] + dark_[1]) * 0.5f * feedback);
                line_[0][at_] = line_[1][at_] = mono;
            }
            left[i] = l * (1 - wet) + outL * wet;
            right[i] = r * (1 - wet) + outR * wet;
            at_ = (at_ + 1) % size;
        }
    }

private:
    double rate_ = 48000, length_ = 0;
    std::vector<float> line_[2];
    std::size_t at_ = 0;
    float dark_[2]{};
};

// Schroeder-Moorer 型(Freeverb の並び): くし形8本を並べて、全域通過4段で散らす
class Reverb : public EffectUnit {
public:
    void prepare(double rate) override {
        constexpr int combs[] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, passes[] = {556, 441, 341, 225};
        for (int side = 0; side < 2; ++side) {
            const auto length = [&](int n) { return static_cast<std::size_t>((n + side * 23) * rate / 44100.0) + 1; };
            for (int i = 0; i < 8; ++i) comb_[side][i] = {std::vector<float>(length(combs[i]), 0.0f)};
            for (int i = 0; i < 4; ++i) pass_[side][i] = {std::vector<float>(length(passes[i]), 0.0f)};
        }
    }
    void process(const std::array<double, 4>& v, double, float* left, float* right, int frames) noexcept override {
        const float feedback = static_cast<float>(0.7 + v[0] * 0.28), damp = static_cast<float>(v[1] * 0.4);
        const float wet = static_cast<float>(v[2]);
        const bool wide = v[3] >= 0.5;
        for (int i = 0; i < frames; ++i) {
            const float l = clean(left[i]), r = clean(right[i]), in = (l + r) * 0.015f;
            float out[2]{};
            for (int side = 0; side < 2; ++side) {
                for (Line& c : comb_[side]) {
                    const float y = c.data[c.at];
                    c.low = clean(y * (1 - damp) + c.low * damp);
                    c.data[c.at] = clean(in + c.low * feedback);
                    c.next();
                    out[side] += y;
                }
                for (Line& p : pass_[side]) {
                    const float y = p.data[p.at];
                    p.data[p.at] = clean(out[side] + y * 0.5f);
                    p.next();
                    out[side] = y - out[side];
                }
            }
            if (!wide) out[0] = out[1] = (out[0] + out[1]) * 0.5f;
            left[i] = l * (1 - wet) + out[0] * wet * 2.0f;
            right[i] = r * (1 - wet) + out[1] * wet * 2.0f;
        }
    }

private:
    struct Line {
        std::vector<float> data;
        std::size_t at = 0;
        float low = 0.0f;
        void next() { at = at + 1 == data.size() ? 0 : at + 1; }
    };
    Line comb_[2][8], pass_[2][4];
};

}  // namespace

std::unique_ptr<EffectUnit> makeEffect(const std::string& type, double sampleRate) {
    std::unique_ptr<EffectUnit> unit;
    if (type == "eq") unit = std::make_unique<Eq>();
    else if (type == "comp") unit = std::make_unique<Compressor>();
    else if (type == "delay") unit = std::make_unique<Delay>();
    else if (type == "reverb") unit = std::make_unique<Reverb>();
    if (unit) unit->prepare(sampleRate);
    return unit;
}

double effectTail(const Effect& effect, double bpm) {
    if (!effect.on) return 0.0;
    if (effect.type == "reverb") return 1.5 + effect.values[0] * 6.0;
    if (effect.type != "delay") return 0.0;
    const double one = delayBeats(effect.values[0]) * 60.0 / bpm, again = feedbackOf(effect.values[1]);
    const double times = again > 0.001 ? std::log(0.001) / std::log(again) + 1 : 1;
    return (std::min)(12.0, one * times);
}

}  // namespace dropa
