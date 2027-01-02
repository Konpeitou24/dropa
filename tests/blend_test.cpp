// Dropa Blend の音を確かめる(OS に依存しない)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../src/effects/blend/BlendParams.h"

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

struct Set {
    double mix = 1, transformer = 0, saturation = 0, pressure = 0;
    bool match = false, bypass = false;
};

std::vector<float> play(const Set& s, double hz, double dbfs) {
    auto dsp = blend::makeDsp();
    dsp->prepare(kRate, 2);
    History history;
    const double v[blend::kCount] = {s.mix, s.transformer, s.saturation, s.pressure, 0.5, s.match ? 1.0 : 0.0,
                                     s.bypass ? 1.0 : 0.0};
    std::vector<float> left(96000);
    for (int i = 0; i < 96000; ++i) left[i] = static_cast<float>(std::pow(10.0, dbfs / 20) * std::sin(2 * kPi * hz * i / kRate));
    std::vector<float> right = left;
    for (int at = 0; at < 96000; at += 256) {
        float* c[2] = {left.data() + at, right.data() + at};
        dsp->process(c, c, 2, (std::min)(256, 96000 - at), v, history);
    }
    return left;
}

double level(const std::vector<float>& x, double hz) {
    double s = 0, c = 0;
    for (int i = 0; i < 24000; ++i) {
        s += x[48000 + i] * std::sin(2 * kPi * hz * i / kRate);
        c += x[48000 + i] * std::cos(2 * kPi * hz * i / kRate);
    }
    return 20 * std::log10(2 * std::sqrt(s * s + c * c) / 24000 + 1e-12);
}

}  // namespace

int main() {
    CHECK(blend::makeDsp()->latency() == 0);
    // 何も掛けなければ同じ大きさのまま。BYPASS は1サンプルも変えない
    Set s;
    CHECK(std::abs(level(play(s, 1000, -12), 1000) + 12) < 0.05);
    s.bypass = true;
    s.saturation = 1;
    const std::vector<float> through = play(s, 1000, -6);
    for (int i = 0; i < 96000; i += 97)
        CHECK(through[i] == static_cast<float>(std::pow(10.0, -6.0 / 20) * std::sin(2 * kPi * 1000 * i / kRate)));
    // 色付けは倍音を足す。MIX が 0 なら効かない
    s = {};
    s.saturation = 1;
    const std::vector<float> hot = play(s, 1000, -12);
    CHECK(level(hot, 3000) - level(hot, 1000) > -40);
    s.mix = 0;
    const std::vector<float> clean = play(s, 1000, -12);
    CHECK(level(clean, 3000) - level(clean, 1000) < -80);
    // AUTO はかける前の大きさに合わせる
    s = {};
    s.pressure = 1;
    s.match = true;
    CHECK(std::abs(level(play(s, 1000, -24), 1000) + 24) < 0.4);
    std::printf("blend_test OK\n");
    return 0;
}
