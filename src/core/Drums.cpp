#include "Drums.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

namespace dropa::drums {
namespace {

constexpr int kRate = 48000;
constexpr double kTau = 6.283185307179586;
constexpr int kPads[] = {36, 37, 38, 39, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 54, 55, 81, 82};

// 毎回同じ音になるように、乱数は自前で持つ
struct Noise {
    std::uint32_t state = 0x2545F491u;
    double next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state / 2147483648.0 - 1.0;
    }
};

// 低い音を削る(1次のフィルター)
struct HighPass {
    double a, in = 0.0, out = 0.0;
    explicit HighPass(double hz) : a(1.0 / (1.0 + kTau * hz / kRate)) {}
    double next(double x) {
        out = a * (out + x - in);
        in = x;
        return out;
    }
};

// 金物の響き: 割り切れない比の矩形波を重ねる
double metal(double t, double base) {
    double sum = 0.0;
    for (const double ratio : {1.0, 1.483, 1.932, 2.546, 2.630, 3.897}) sum += std::sin(kTau * base * ratio * t) > 0 ? 1.0 : -1.0;
    return sum / 6.0;
}

// 響きの粒: 割り切れない高さの正弦波をたくさん重ねる。高い音ほど遅れて立ち上がる(叩いた力が上の倍音へ移っていくため)
void addModes(std::vector<float>& data, Noise& noise, int count, double lowHz, double highHz, double bloom, double lowTail,
              double highTail, double gain) {
    for (int m = 0; m < count; ++m) {
        const double place = (m + 0.5 * (noise.next() + 1.0)) / count;  // 低い方から高い方へ 0〜1(音の高さは対数で均等)
        const double hz = lowHz * std::pow(highHz / lowHz, place);
        const double rise = 0.001 + bloom * place * place, fall = lowTail * std::pow(highTail / lowTail, place);
        const double amp = gain * (0.35 + 0.65 * std::abs(noise.next())) * std::min(1.0, std::sqrt(hz / 3000.0));  // 低い方は控えめ
        // 回転させて正弦波を作る(sin を毎回呼ぶより速い)
        const double w = kTau * hz / kRate, c = std::cos(w), s = std::sin(w), start = noise.next() * kTau;
        double x = std::cos(start), y = std::sin(start), tail = amp, early = 1.0;
        const double down = std::exp(-1.0 / (fall * kRate)), up = std::exp(-1.0 / (rise * kRate));
        for (float& out : data) {
            out += static_cast<float>(y * tail * (1.0 - early));
            const double next = x * c - y * s;
            y = x * s + y * c;
            x = next;
            tail *= down;
            early *= up;
        }
    }
}

// クラッシュ: 叩いた所の低めの当たり → 少し遅れて広がる、ホワイトノイズのような高い響き
// ライド: スティックの硬い一打と芯の音が残り、その下で薄い響きが長く続く
std::vector<float> bigCymbal(bool crash) {
    std::vector<float> data(static_cast<std::size_t>((crash ? 3.2 : 2.8) * kRate));
    Noise noise;
    if (crash) addModes(data, noise, 420, 1800.0, 16000.0, 0.035, 1.1, 0.55, 0.0095);
    else addModes(data, noise, 150, 420.0, 11000.0, 0.012, 1.4, 0.45, 0.0078);
    if (!crash) {  // 芯の音(鐘のような決まった高さ)
        for (const auto& [hz, level, fall] : {std::array<double, 3>{525.0, 0.038, 0.9}, {1270.0, 0.052, 0.7}, {3180.0, 0.085, 0.45}, {4620.0, 0.045, 0.3}}) {
            for (std::size_t i = 0; i < data.size(); ++i) {
                const double t = static_cast<double>(i) / kRate;
                data[i] += static_cast<float>(std::sin(kTau * hz * t) * level * std::exp(-t / fall));
            }
        }
    }
    HighPass high(crash ? 4500 : 6000), twice(crash ? 3500 : 6000), tight(3000);  // ノイズの低い所は使わない
    const double seconds = static_cast<double>(data.size()) / kRate;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double hiss = twice.next(high.next(noise.next()));
        const double wash = crash ? (1.0 - std::exp(-t / 0.022)) * (0.18 * std::exp(-t / 0.35) + 0.045 * std::exp(-t / 1.0))
                                  : 0.026 * std::exp(-t / 0.6);
        const double click = noise.next() * (crash ? 0.07 : 0.22) * std::exp(-t / (crash ? 0.006 : 0.0025));
        const double strike = crash ? tight.next(click) : click;
        const double edge = std::min({1.0, t / 0.0007, (seconds - t) / 0.25});
        data[i] = static_cast<float>(std::clamp((data[i] + hiss * wash + strike) * edge, -1.0, 1.0));
    }
    return data;
}

std::vector<float> render(int pitch) {
    if (pitch == 49 || pitch == 51) return bigCymbal(pitch == 49);
    const bool cymbal = isCymbal(pitch);
    const double seconds = pitch == 52 ? 1.6 : pitch == 81 ? 1.4 : cymbal ? 0.9 : 0.6;
    std::vector<float> data(static_cast<std::size_t>(seconds * kRate));
    Noise noise;
    HighPass high(pitch == 39 ? 900 : pitch == 38 ? 1400 : pitch == 52 ? 3000 : 7000), again(pitch == 52 ? 3000 : 7000);
    double phase = 0.0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const auto decay = [t](double length) { return std::exp(-t / length); };
        double v = 0.0;
        switch (pitch) {
            case 36:  // キック: 高い所から一気に下がる正弦波と、叩いた瞬間の音
                phase += (46 + 120 * decay(0.035)) / kRate;
                v = std::sin(kTau * phase) * decay(0.17) + noise.next() * 0.25 * decay(0.002);
                break;
            case 38:  // スネア: 胴の鳴りと響き線
                v = std::sin(kTau * 188 * t) * 0.55 * decay(0.06) + high.next(noise.next()) * 0.7 * decay(0.09);
                break;
            case 37:  // リム
                v = (std::sin(kTau * 1720 * t) + std::sin(kTau * 830 * t)) * 0.4 * decay(0.012);
                break;
            case 39: {  // クラップ: ずれた手拍子を3回と余韻
                const double burst = t < 0.03 ? std::exp(-std::fmod(t, 0.01) / 0.003) : std::exp(-(t - 0.03) / 0.07);
                v = high.next(noise.next()) * 0.65 * burst;
                break;
            }
            case 41:
            case 43:
            case 45:
            case 47:
            case 48:
            case 50: {  // タム
                // 低い順に 6 種(GM の並び)
                const double base = pitch == 41 ? 66 : pitch == 43 ? 78 : pitch == 45 ? 90 : pitch == 47 ? 128 : pitch == 48 ? 150 : 176;
                phase += (base * (1.0 + 0.5 * decay(0.05))) / kRate;
                v = std::sin(kTau * phase) * 0.85 * decay(0.16) + noise.next() * 0.12 * decay(0.02);
                break;
            }
            case 54: {  // タンバリン: 小さな円盤が2回鳴る
                const double hit = decay(0.07) + (t > 0.025 ? 0.7 * std::exp(-(t - 0.025) / 0.05) : 0.0);
                v = (high.next(noise.next()) * 0.35 + again.next(metal(t, 2900)) * 0.4) * hit;
                break;
            }
            case 81:  // トライアングル: 割り切れない倍音が長く伸びる
                v = (std::sin(kTau * 1760 * t) * 0.3 + std::sin(kTau * 4781 * t) * 0.2 + std::sin(kTau * 7902 * t) * 0.1) * decay(0.4);
                break;
            case 82:  // シェイカー: 粒がふくらんで消える
                v = high.next(noise.next()) * 0.55 * std::min(1.0, t / 0.025) * decay(0.04);
                break;
            default: {  // 金物
                const double length = pitch == 42 ? 0.022 : pitch == 44 ? 0.035 : pitch == 46 ? 0.24 : pitch == 52 ? 0.38 : pitch == 55 ? 0.2 : 0.5;
                const double bed = again.next(high.next(noise.next() * 0.6 + metal(t, pitch == 52 ? 297 : pitch == 55 ? 540 : 405)));
                v = bed * 0.55 * decay(length);
                break;
            }
        }
        // 始まりと終わりでブツッと鳴らないようにする
        const double edge = std::min({1.0, t / 0.0007, (seconds - t) / 0.02});
        data[i] = static_cast<float>(std::clamp(v * edge, -1.0, 1.0));
    }
    return data;
}

}  // namespace

bool isPad(int pitch) {
    if (pitch >= kFirstCustom && pitch <= kLastCustom) return true;
    return std::find(std::begin(kPads), std::end(kPads), pitch) != std::end(kPads);
}

bool chokes(int pitch, int ringing) { return (pitch == 42 || pitch == 44) && ringing == 46; }

bool isCymbal(int pitch) { return pitch == 46 || pitch == 49 || pitch == 51 || pitch == 52 || pitch == 55; }

double seconds(const Sample& sample) {
    if (sample.rate <= 0 || sample.channels <= 0) return 0.0;
    std::size_t end = sample.data.size();
    while (end > 0 && std::abs(sample.data[end - 1]) < 0.001f) --end;
    const std::size_t channels = static_cast<std::size_t>(sample.channels);
    return static_cast<double>((end + channels - 1) / channels) / sample.rate;
}

SamplePtr builtin(int pitch) {
    // 一度だけ作って使い回す
    static const std::map<int, SamplePtr> sounds = [] {
        std::map<int, SamplePtr> made;
        for (const int p : kPads) {
            made[p] = std::make_shared<const Sample>(Sample{"builtin-" + std::to_string(p), "", kRate, 1, render(p)});
        }
        return made;
    }();
    const auto found = sounds.find(pitch);
    return found == sounds.end() ? nullptr : found->second;
}

}  // namespace dropa::drums
