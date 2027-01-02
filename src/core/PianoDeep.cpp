// 低い鍵の声。実物を測った値(PianoDeep.h)をそのまま鳴らす
#include <algorithm>
#include <cmath>

#include "Piano.h"
#include "PianoDeep.h"

namespace dropa {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kT60 = 6.907755278982137;  // 60dB 小さくなるまでの秒数との換算
constexpr double kDeepLevel[5] = {0.045, 0.032, 0.045, 0.1, 0.11};  // 測定値の声の大きさ(隣の鍵とそろえる)

constexpr double kHiss[5] = {0.001, 0.004, 0.0025, 0.002, 0.002};
}  // namespace

// 低音: C7 の録音を倍音1本ずつ測った高さ・消え方・うねり・左右の大きさのまま鳴らす(響板や部屋は通さない)
void Piano::strikeDeep(int pitch, float velocity, float mix, double damp) {
    const float blow = std::clamp(velocity, 0.0f, 1.0f);
    const double hard = 0.2 + 0.8 * blow, loud = std::pow(hard, 1.25), strong = std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0);
    const int key = std::clamp((pitch - 23) / 4, 0, 4);  // 一番近い、測った鍵
    const double shift = std::pow(2.0, (pitch - kDeepKeys[key]) / 12.0);
    Voice& v = allocate(pitch);
    v.deep = true;
    v.forceAt = v.forceLength = 0;
    int count = 0;
    for (int n = 0; n < kDeepPartials; ++n) {
        for (int layer = 0; layer < 2; ++layer) {
            const double share = layer == 0 ? 1.0 - strong : strong;
            if (share <= 0.0) continue;
            const float* p = kDeepData[layer][key][n];  // 高さ×3, 速さ×3, 大きさ×3, 左の割合, 左右の位相差
            const int weakest = p[6] < p[7] ? (p[6] < p[8] ? 0 : 2) : (p[7] < p[8] ? 1 : 2);
            const float sign = std::sin((n + 1) * kPi * 0.134) < 0.0 ? -1.0f : 1.0f;  // 叩く位置で、倍音ごとに向きが変わる
            for (int i = 0; i < 3; ++i) {
                const double f = p[i] * shift;
                if (f > 0.45 * rate_ || (n >= 24 && i == weakest)) continue;  // 上の倍音は2つの揺れで足りる
                const double keep = std::exp(-p[3 + i] / rate_), turn = 2.0 * kPi * f / rate_, size = p[6 + i] * share * mix;
                const int k = count++;
                v.re[k] = sign;
                v.im[k] = v.push[k] = 0.0f;
                v.cos[k] = static_cast<float>(keep * std::cos(turn));
                v.sin[k] = static_cast<float>(keep * std::sin(turn));
                v.gain[k] = static_cast<float>(size * std::sqrt(2.0 * p[9]));
                const double right = size * std::sqrt(2.0 * (1.0 - p[9]));  // 左右の位相をずらすと、広がりが出る
                v.gainRight[k] = static_cast<float>(right * std::cos(p[10]));
                v.gainQuad[k] = static_cast<float>(-right * std::sin(p[10]));
                v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) * (1.0 + f / 3000.0) / rate_));
            }
        }
    }
    for (; count % 4 != 0; ++count) v.re[count] = v.im[count] = v.cos[count] = v.sin[count] = v.push[count] = v.gain[count] = v.gainRight[count] = v.gainQuad[count] = v.damper[count] = 0.0f;
    v.count = count;
    v.left = v.right = static_cast<float>(kDeepLevel[key] * loud);
    v.rise = 1.0f;
    v.hiss = static_cast<float>(kHiss[key] * loud * loud * mix);  // 叩いた瞬間の、倍音ではない「サッ」という雑音
    v.seed = 0x9e3779b9u * static_cast<std::uint32_t>(pitch) + v.age;
}

}  // namespace dropa
