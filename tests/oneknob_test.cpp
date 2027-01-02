// Dropa Oneknob Comp の音を確かめる(OS に依存しない)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../src/effects/oneknob/OneknobParams.h"

using namespace dropa::fx;

#define CHECK(x)                                                      \
    do {                                                              \
        if (!(x)) {                                                   \
            std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); \
            std::exit(1);                                             \
        }                                                             \
    } while (false)

namespace {

constexpr double kPi = 3.14159265358979323846, kRate = 48000;

struct Result {
    double range, loudness, peak, down;  // 大小の差、入口との大きさの差、山、一番下げた量(dB)
};

// 0.5 秒ごとに大きい所と小さい所が入れ替わる音を 8 秒
Result play(double amount, bool ott, bool soft, double scale) {
    auto dsp = oneknob::makeDsp();
    dsp->prepare(kRate, 2);
    History history;
    const double v[oneknob::kCount] = {amount, ott ? 1.0 : 0.0, soft ? 1.0 : 0.0, 0};
    std::vector<float> in(static_cast<std::size_t>(kRate * 8));
    for (std::size_t i = 0; i < in.size(); ++i) {
        const double t = i / kRate, level = (i / 24000) % 2 == 0 ? 0.4 : 0.1;
        in[i] = static_cast<float>(scale * level / 1.4 *
                                   (std::sin(2 * kPi * 220 * t) + 0.4 * std::sin(2 * kPi * 1500 * t) + 0.2 * std::sin(2 * kPi * 6000 * t)));
    }
    std::vector<float> left = in, right = in;
    float* c[2] = {left.data(), right.data()};
    dsp->process(c, c, 2, static_cast<int>(in.size()), v, history);
    double loud = 0, quiet = 0, before = 0, after = 0, peak = 0;
    for (std::size_t i = 48000 * 4; i < in.size(); ++i) {
        ((i / 24000) % 2 == 0 ? loud : quiet) += static_cast<double>(left[i]) * left[i];
        before += static_cast<double>(in[i]) * in[i];
        after += static_cast<double>(left[i]) * left[i];
    }
    for (const float x : left) peak = (std::max)(peak, static_cast<double>(std::fabs(x)));
    float gain = 1;
    for (unsigned k = history.count() - History::kSize; k < history.count(); ++k) gain = (std::min)(gain, history.at(k).gain);
    return {10 * std::log10(loud / quiet), 10 * std::log10(after / before), peak, -20 * std::log10(gain)};
}

}  // namespace

int main() {
    CHECK(oneknob::makeDsp()->latency() == 0);
    // 0 は何もしない。回すほど下げる量が増えて、大小の差が縮む
    const Result none = play(0, false, false, 1);
    CHECK(none.down < 0.01 && std::abs(none.loudness) < 0.2);
    double range = none.range + 0.01;
    for (const double amount : {0.25, 0.5, 0.75, 1.0}) {
        const Result r = play(amount, false, false, 1);
        std::printf("comp %3.0f: range %.1f down %.1f level %+.2f peak %.2f\n", amount * 100, r.range, r.down, r.loudness, r.peak);
        CHECK(r.range < range);
        range = r.range;
        CHECK(std::abs(r.loudness) < 1.0);  // 大きさは自動で合わせる
        CHECK(r.peak < 1.0);
    }
    CHECK(play(0.25, false, false, 1).down > 2 && play(0.25, false, false, 1).down < 6);
    CHECK(play(0.75, false, false, 1).down > 10);
    // 入る音が小さくても同じように効く
    CHECK(std::abs(play(0.5, false, false, 0.25).down - play(0.5, false, false, 1).down) < 1.5);
    // OTT はもっと差を縮める
    CHECK(play(0.5, true, false, 1).range < play(0.5, false, false, 1).range - 1);
    CHECK(play(1.0, true, false, 2.4).peak < 1.0);
    // BYPASS は1サンプルも変えない
    auto dsp = oneknob::makeDsp();
    dsp->prepare(kRate, 2);
    History history;
    const double v[oneknob::kCount] = {1, 1, 1, 1};
    float left[64], right[64];
    for (int i = 0; i < 64; ++i) left[i] = right[i] = static_cast<float>(std::sin(i * 0.3));
    float* c[2] = {left, right};
    dsp->process(c, c, 2, 64, v, history);
    for (int i = 0; i < 64; ++i) CHECK(left[i] == static_cast<float>(std::sin(i * 0.3)));
    std::printf("oneknob_test OK\n");
    return 0;
}
