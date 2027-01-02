// Dropa 76 Comp の音を確かめる(OS に依存しない)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../src/effects/comp76/Comp76Params.h"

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
    double in = 0, out = 0, attack = 0.5, release = 0.5;
    int ratio = comp76::k4;
    bool bypass = false;
    double send = 0, transformer = 0, saturation = 0, pressure = 0, trueOut = 0;
    bool match = false;
};
struct Run {
    std::vector<float> x;
    float down = 0;
    unsigned overs = 0;
};

// 2秒鳴らす。後ろ半分を quiet 倍にできる
Run play(const Set& s, double hz, double dbfs, double quiet = 1.0, double seconds = 2.0, double cut = 1.0) {
    auto dsp = comp76::makeDsp();
    dsp->prepare(kRate, 2);
    History history;
    double v[comp76::kCount] = {comp76::inputValue(s.in), comp76::outputValue(s.out), s.attack, s.release,
                                comp76::ratioValue(s.ratio), s.bypass ? 1.0 : 0.0, 0, s.send, s.transformer, s.saturation,
                                s.pressure, comp76::outputValue(s.trueOut), s.match ? 1.0 : 0.0};
    const int total = static_cast<int>(kRate * seconds);
    Run run;
    run.x.resize(total);
    const double amp = std::pow(10.0, dbfs / 20.0);
    for (int i = 0; i < total; ++i)
        run.x[i] = static_cast<float>(amp * (i < kRate * cut ? 1.0 : quiet) * std::sin(2 * kPi * hz * i / kRate));
    std::vector<float> right = run.x;
    for (int at = 0; at < total; at += 256) {
        float* c[2] = {run.x.data() + at, right.data() + at};
        dsp->process(c, c, 2, (std::min)(256, total - at), v, history);
        if (at == total - 256 * 4) history.takeMeter(0);
    }
    run.down = history.takeMeter(0);
    run.overs = history.overs();
    return run;
}

double level(const Run& run, double from, double seconds, double hz) {
    double s = 0, c = 0;
    const int first = static_cast<int>(from * kRate), n = static_cast<int>(seconds * kRate);
    for (int i = 0; i < n; ++i) {
        s += run.x[first + i] * std::sin(2 * kPi * hz * i / kRate);
        c += run.x[first + i] * std::cos(2 * kPi * hz * i / kRate);
    }
    return 20 * std::log10(2 * std::sqrt(s * s + c * c) / n + 1e-12);
}

}  // namespace

int main() {
    // 静かな音はそのまま
    Set s;
    const double quiet = level(play(s, 1000, -36), 1.0, 0.5, 1000);
    std::printf("quiet -36 -> %.2f\n", quiet);
    CHECK(std::abs(quiet + 36) < 0.2);
    // レシオが高いほど平らになる(入力を 10dB 上げた時の出力の上がり方)
    double last = 10;
    for (int r = 0; r < 5; ++r) {
        s = {};
        s.ratio = r;
        const Run a = play(s, 1000, -8), b = play(s, 1000, 2);
        const double rise = level(b, 1.0, 0.5, 1000) - level(a, 1.0, 0.5, 1000);
        std::printf("ratio %d: rise %.2f dB, down %.1f / %.1f\n", r, rise, a.down, b.down);
        CHECK(rise > 0 && rise < 3.5);
        if (r < 4) CHECK(rise < last);
        last = rise;
        CHECK(b.down > a.down && a.down > 2);
    }
    // 入力を上げるほど深くかかる。出力は深さを変えない
    s = {};
    const float soft = play(s, 1000, -12).down;
    s.in = 12;
    const Run hard = play(s, 1000, -12);
    CHECK(hard.down > soft + 5);
    s.out = -10;
    CHECK(std::abs(play(s, 1000, -12).down - hard.down) < 0.01);
    // 戻り。7 は 1 より早く元の大きさになる
    double back[2];
    for (int i = 0; i < 2; ++i) {
        s = {};
        s.in = 12;
        s.release = i;
        back[i] = level(play(s, 1000, -10, 0.05, 2.0), 1.15, 0.1, 1000);
    }
    std::printf("after 150ms: slow %.1f fast %.1f\n", back[0], back[1]);
    CHECK(back[1] > back[0] + 4);
    // 短い音の後は、長く続いた音の後より早く戻る
    s = {};
    s.in = 12;
    auto recover = [&](double cut) {
        const Run r = play(s, 1000, -10, 0.05, cut + 0.5, cut);
        return level(r, cut + 0.3, 0.1, 1000);
    };
    CHECK(recover(0.03) > recover(1.5) + 0.5);
    // 歪みは小さく、全押しで増える
    auto third = [&](int ratio) {
        Set t;
        t.ratio = ratio;
        t.in = 6;
        t.release = 0;
        const Run r = play(t, 1000, -10);
        const double one = level(r, 1.0, 0.5, 1000);
        return std::pair<double, double>{level(r, 1.0, 0.5, 2000) - one, level(r, 1.0, 0.5, 3000) - one};
    };
    const auto normal = third(comp76::k4), all = third(comp76::kAll);
    std::printf("harmonics 4:1 %.1f %.1f / all %.1f %.1f dB\n", normal.first, normal.second, all.first, all.second);
    CHECK(normal.first < -40 && normal.second < -40);
    CHECK(all.first > normal.first + 6);
    // バイパスは元のまま
    s = {};
    s.bypass = true;
    const Run through = play(s, 100, -3);
    for (int i = 0; i < 20000; ++i) CHECK(std::abs(through.x[i] - static_cast<float>(std::pow(10.0, -0.15) * std::sin(2 * kPi * 100 * i / kRate))) < 1e-5);
    s = {};
    s.out = 24;
    CHECK(play(s, 1000, -6).overs > 0);
    s.out = 0;
    CHECK(play(s, 1000, -30).overs == 0);
    // SEND 100 で下が全部 0 なら元の音の大きさのまま。INPUT や RATIO は関係しない
    for (double hz : {60.0, 1000.0, 10000.0, 18000.0}) {
        s = {};
        s.send = 1;
        s.in = 24;
        s.ratio = comp76::kAll;
        CHECK(std::abs(level(play(s, hz, -10), 1.0, 0.5, hz) + 10) < 0.05);
    }
    // 途中の混ぜ具合でも高い音が打ち消し合わない
    s = {};
    s.send = 0.5;
    for (double hz : {100.0, 15000.0}) CHECK(std::abs(level(play(s, hz, -36), 1.0, 0.5, hz) + 36) < 0.3);
    // 下の3つは倍音を足す。SEND が 0 なら効かない
    for (int knob = 0; knob < 2; ++knob) {
        s = {};
        s.send = 1;
        (knob == 0 ? s.transformer : s.saturation) = 1;
        const double hz = knob == 0 ? 80.0 : 1000.0;
        const Run r = play(s, hz, -10);
        const double third = level(r, 1.0, 0.5, hz * 3) - level(r, 1.0, 0.5, hz);
        std::printf("colour %d third %.1f dB\n", knob, third);
        CHECK(third > -45);
    }
    s = {};
    const double bare = level(play(s, 1000, -10), 1.0, 0.5, 1000);
    s.transformer = s.saturation = s.pressure = 1;
    CHECK(std::abs(level(play(s, 1000, -10), 1.0, 0.5, 1000) - bare) < 1e-6);
    // 押し出しは小さい音を持ち上げる
    s = {};
    s.send = 1;
    s.pressure = 1;
    CHECK(level(play(s, 1000, -36), 1.0, 0.5, 1000) > -30);
    // AUTO はかける前の大きさに合わせ、TrueOut はその後に効く
    for (double in : {0.0, 24.0}) {
        s = {};
        s.in = in;
        s.out = -6;
        s.match = true;
        const double got = level(play(s, 1000, -12, 1.0, 5.0, 5.0), 4.0, 0.5, 1000);
        std::printf("auto in %.0f -> %.2f\n", in, got);
        CHECK(std::abs(got + 12) < 0.6);
        s.trueOut = -6;
        CHECK(std::abs(level(play(s, 1000, -12, 1.0, 5.0, 5.0), 4.0, 0.5, 1000) + 18) < 0.6);
    }
    // でたらめな値でも壊れない
    auto dsp = comp76::makeDsp();
    dsp->prepare(44100, 2);
    History history;
    std::vector<float> noise(512);
    float* c[2] = {noise.data(), noise.data()};
    for (int b = 0; b < 500; ++b) {
        for (float& x : noise) x = b % 100 < 70 ? (std::rand() / static_cast<float>(RAND_MAX)) * 2 - 1 : 0.0f;
        double v[comp76::kCount];
        for (double& value : v) value = std::rand() % 101 / 100.0;
        dsp->process(c, c, 2, 512, v, history);
        for (float x : noise) CHECK(std::isfinite(x) && std::abs(x) < 100);
    }
    std::printf("comp76_test OK\n");
}
