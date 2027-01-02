// 1オクターブ下の低音を作る。50〜110Hz を取り出し、1周おきに裏返すと半分の高さになる。
// 裏返すのは波が 0 を通る所なので段差が出ず、大きさは元の低音にそのまま付いていく。
// 画面のランプは History の 4 つのメーターに高さごとの大きさを入れる
#include <algorithm>
#include <cmath>

#include "../limiter/OverCheck.h"
#include "SubParams.h"

namespace dropa::fx::sub {
namespace {

constexpr double kPi = 3.14159265358979323846;

// 2次のフィルター(Cytomic の SVF)。途中で高さを変えても暴れない
struct Svf {
    double a1 = 0, a2 = 0, a3 = 0, k = 1, ic1 = 0, ic2 = 0, v1 = 0, v2 = 0;
    void set(double hz, double q, double rate) {
        const double g = std::tan(kPi * (std::min)(hz, rate * 0.45) / rate);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void run(double x) {
        const double v3 = x - ic2;
        v1 = a1 * ic1 + a2 * v3;
        v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
    }
    double low(double x) { run(x); return v2; }
    double high(double x) { run(x); return x - k * v1 - v2; }
    void clear() { ic1 = ic2 = v1 = v2 = 0; }
};

// 4次の Butterworth の2段
constexpr double kQ1 = 0.5411961, kQ2 = 1.3065630;

class SubDsp : public Dsp {
public:
    void prepare(double sampleRate, int) override {
        rate_ = sampleRate > 0 ? sampleRate : 48000.0;
        over_.prepare(0);
        reset();
    }
    void reset() override {
        pick_[0].set(50, kQ1, rate_);
        pick_[1].set(50, kQ2, rate_);
        pick_[2].set(110, kQ1, rate_);
        pick_[3].set(110, kQ2, rate_);
        floor_.set(18, 0.707, rate_);
        for (Svf& f : pick_) f.clear();
        for (Svf& f : smooth_) f.clear();
        for (Svf& f : shelf_) f.clear();
        floor_.clear();
        over_.reset();
        env_ = gate_ = 0;
        previous_ = 0;
        since_ = 0;
        sign_ = 1;
        armed_ = false;
        locked_ = steady_ = 0;
        last_ = 0;
        hz_ = 80;
        started_ = false;
        track();
    }
    int latency() const override { return 0; }

    void process(const float* const* in, float* const* out, int channels, int samples, const double* values,
                 History& history) override {
        const double level = levelGain(values[kLevel]), db = boostDb(values[kBoost]);
        const double mix = values[kBypass] >= 0.5 ? 0.0 : 1.0;
        if (!started_) {
            level_ = level;
            db_ = db;
            mix_ = mix;
            shelve();
            started_ = true;
        }
        const double ease = 1.0 - std::exp(-1.0 / (0.01 * rate_));
        const double release = std::exp(-1.0 / (0.05 * rate_));
        double lamps[kLamps] = {};
        bool over = false;
        for (int i = 0; i < samples; ++i) {
            level_ += (level - level_) * ease;
            mix_ += (mix - mix_) * ease;
            if ((i & 31) == 0) {
                db_ += (db - db_) * (1.0 - std::pow(1.0 - ease, 32));
                shelve();
                track();
            }
            double dry[2] = {in[0][i], in[channels > 1 ? 1 : 0][i]};
            const double sub = make((dry[0] + dry[1]) * 0.5, release, ease);
            const double heard = std::abs(sub) * level_ * mix_;
            if (heard > 0.0005 && steady_ >= 3) {  // 高さが落ち着くまでは点けない
                const int lamp = nearest(hz_ * 0.5);
                lamps[lamp] = (std::max)(lamps[lamp], heard);
            }
            float frame[2] = {};
            for (int c = 0; c < channels; ++c) {
                // 低音のブーストは元の音と作った音の両方にかける
                Svf& s = shelf_[c];
                const double x = dry[c] + sub * level_;
                s.run(x);
                const double boosted = x + s.k * (a_ - 1.0) * s.v1 + (a_ * a_ - 1.0) * s.v2;
                out[c][i] = static_cast<float>(dry[c] + (boosted - dry[c]) * mix_);
                frame[c] = out[c][i];
            }
            over |= over_.push(frame, channels, 1.0f, true);
        }
        for (int l = 0; l < kLamps; ++l) history.meter(l, static_cast<float>(lamps[l]));
        if (over) history.reportOver();
    }

private:
    static int nearest(double hz) {
        int best = 0;
        for (int l = 1; l < kLamps; ++l)
            if (std::abs(std::log(hz / kLampHz[l])) < std::abs(std::log(hz / kLampHz[best]))) best = l;
        return best;
    }
    // 作る音の高さに合わせて、余分な上の成分を落とす場所を動かす
    void track() {
        const double cut = (std::max)(30.0, (std::min)(80.0, hz_ * 0.5 * 1.35));
        smooth_[0].set(cut, kQ1, rate_);
        smooth_[1].set(cut, kQ2, rate_);
    }
    // 低い所を持ち上げる棚(90Hz が半分の上がり)
    void shelve() {
        a_ = std::pow(10.0, db_ / 40.0);
        for (Svf& s : shelf_) s.set(90.0 / std::sqrt(a_), 0.707, rate_);
    }
    double make(double x, double release, double ease) {
        const double band = pick_[3].low(pick_[2].low(pick_[1].high(pick_[0].high(x))));
        env_ = (std::max)(std::abs(band), env_ * release);
        since_ += 1.0;
        if (band < -0.25 * env_) armed_ = true;
        if (armed_ && previous_ < 0.0 && band >= 0.0 && env_ > 0.001) {
            armed_ = false;
            const double late = band / (band - previous_);  // 0 を通ったのは何サンプル前か
            const double period = since_ - late;
            since_ = late;
            const double hz = rate_ / period;
            steady_ = std::abs(hz - last_) < hz * 0.08 ? (std::min)(steady_ + 1, 3) : 0;
            last_ = hz;
            if (hz > 47.0 && hz < 118.0) {
                hz_ += (hz - hz_) * (locked_ ? 0.5 : 1.0);
                locked_ = (std::min)(locked_ + 1, 2);
            } else {
                locked_ = 0;
            }
            sign_ = -sign_;
        }
        if (since_ > rate_ / 45.0) locked_ = steady_ = 0;
        previous_ = band;
        gate_ += ((locked_ >= 2 ? 1.0 : 0.0) - gate_) * ease;
        const double half = smooth_[1].low(smooth_[0].low(band * sign_));
        return floor_.high(half) * gate_ * 1.18;  // 裏返すと下の音は 0.85 倍になる分を戻す
    }

    double rate_ = 48000.0;
    Svf pick_[4], smooth_[2], shelf_[2], floor_;
    limiter::OverCheck over_;
    double env_ = 0, gate_ = 0, previous_ = 0, since_ = 0, sign_ = 1, hz_ = 80, last_ = 0;
    double level_ = 0, db_ = 0, mix_ = 1, a_ = 1;
    int locked_ = 0, steady_ = 0;
    bool armed_ = false, started_ = false;
};

}  // namespace

std::unique_ptr<Dsp> makeDsp() { return std::make_unique<SubDsp>(); }

}  // namespace dropa::fx::sub
