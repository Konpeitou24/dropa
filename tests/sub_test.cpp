// Dropa Sub の音を確かめる(OS に依存しない)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../src/effects/sub/SubParams.h"

using namespace dropa::fx;

#define CHECK(x)                                                      \
    do {                                                              \
        if (!(x)) {                                                   \
            std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); \
            std::exit(1);                                             \
        }                                                             \
    } while (false)

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Run {
    std::vector<float> left, right;
    float lamps[4] = {};
    unsigned overs = 0;
};

Run play(double rate, double hz, double amp, double level, double boost, double bypass, double seconds = 1.5) {
    auto dsp = sub::makeDsp();
    dsp->prepare(rate, 2);
    History history;
    double values[sub::kCount] = {level, boost, bypass};
    const int total = static_cast<int>(rate * seconds);
    Run run;
    run.left.resize(total);
    for (int i = 0; i < total; ++i) run.left[i] = static_cast<float>(amp * std::sin(2 * kPi * hz * i / rate));
    run.right = run.left;
    for (int at = 0; at < total; at += 256) {
        float* c[2] = {run.left.data() + at, run.right.data() + at};
        dsp->process(c, c, 2, (std::min)(256, total - at), values, history);
    }
    for (int l = 0; l < 4; ++l) run.lamps[l] = history.takeMeter(l);
    run.overs = history.overs();
    return run;
}

// 後ろ 1 秒の、ある高さの成分の大きさ
double at(const Run& run, double rate, double hz) {
    const int n = static_cast<int>(rate), from = static_cast<int>(run.left.size()) - n;
    double s = 0, c = 0;
    for (int i = 0; i < n; ++i) {
        s += run.left[from + i] * std::sin(2 * kPi * hz * i / rate);
        c += run.left[from + i] * std::cos(2 * kPi * hz * i / rate);
    }
    return 2 * std::sqrt(s * s + c * c) / n;
}

}  // namespace

int main() {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double hz : {56.0, 68.0, 80.0, 100.0}) {
            const Run run = play(rate, hz, 0.25, std::sqrt(0.5), 0, 0);  // 作る音は等倍
            const double half = at(run, rate, hz / 2), dry = at(run, rate, hz), third = at(run, rate, hz * 1.5);
            std::printf("rate %.0f in %.0f: sub %.3f dry %.3f 1.5x %.4f\n", rate, hz, half, dry, third);
            CHECK(half > 0.08 && half < 0.3);
            CHECK(dry > 0.2 && dry < 0.3);
            CHECK(third < half * 0.25);
        }
    }
    // 高い音からは作らない
    for (double hz : {200.0, 440.0, 2000.0}) {
        const Run run = play(48000, hz, 0.5, 1, 0, 0);
        CHECK(at(run, 48000, hz / 2) < 0.01);
        CHECK(std::abs(at(run, 48000, hz) - 0.5) < 0.01);
    }
    // 大きさは元の低音に付いていく
    const double loud = at(play(48000, 80, 0.4, 0.7, 0, 0), 48000, 40), soft = at(play(48000, 80, 0.04, 0.7, 0, 0), 48000, 40);
    CHECK(std::abs(loud / soft - 10) < 0.5);
    // ランプは作った音の高さ
    for (int l = 0; l < 4; ++l) {
        const Run run = play(48000, sub::kLampHz[l] * 2, 0.4, 0.7, 0, 0);
        std::printf("lamp %d: %.3f %.3f %.3f %.3f\n", l, run.lamps[0], run.lamps[1], run.lamps[2], run.lamps[3]);
        for (int other = 0; other < 4; ++other) CHECK((run.lamps[other] > 0) == (other == l));
    }
    // バイパスと量 0 は元のまま
    for (int mode = 0; mode < 2; ++mode) {
        const Run run = play(48000, 80, 0.4, mode ? 0 : 1, mode ? 0 : 1, mode ? 0 : 1);
        for (size_t i = 0; i < run.left.size(); ++i)
            CHECK(std::abs(run.left[i] - static_cast<float>(0.4 * std::sin(2 * kPi * 80 * i / 48000.0))) < 1e-5);
    }
    // ブーストは低い所だけ持ち上げる
    const double low = at(play(48000, 30, 0.1, 0, 1, 0), 48000, 30), high = at(play(48000, 1000, 0.1, 0, 1, 0), 48000, 1000);
    std::printf("boost 30Hz %.1f dB, 1kHz %.2f dB\n", 20 * std::log10(low / 0.1), 20 * std::log10(high / 0.1));
    CHECK(low > 0.24 && low < 0.36);
    CHECK(std::abs(high - 0.1) < 0.002);
    CHECK(play(48000, 80, 0.9, 1, 1, 0).overs > 0);
    CHECK(play(48000, 80, 0.2, 0.5, 0, 0).overs == 0);
    // 無音と雑音でも壊れない
    auto dsp = sub::makeDsp();
    dsp->prepare(48000, 2);
    History history;
    std::vector<float> noise(512);
    float* c[2] = {noise.data(), noise.data()};
    for (int b = 0; b < 400; ++b) {
        for (float& x : noise) x = b < 200 ? (std::rand() / static_cast<float>(RAND_MAX)) * 2 - 1 : 0.0f;
        double values[sub::kCount] = {std::rand() % 101 / 100.0, std::rand() % 101 / 100.0, b % 50 < 10 ? 1.0 : 0.0};
        dsp->process(c, c, 2, 512, values, history);
        for (float x : noise) CHECK(std::isfinite(x) && std::abs(x) < 20);
    }
    std::printf("sub_test OK\n");
}
