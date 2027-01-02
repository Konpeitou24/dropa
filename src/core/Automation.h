#pragma once
// 音量のオートメーション。点は拍の順。値は音量の倍率(0〜2)
#include <algorithm>
#include <cmath>
#include <vector>

namespace dropa {

struct AutoPoint {
    double beat;
    double value;
    bool operator==(const AutoPoint& other) const { return beat == other.beat && value == other.value; }
};

// beat の時点の倍率。画面の線と同じになるように、つまみの目盛り(平方根)の上でまっすぐつなぐ。点が無ければ 1
inline float automationGain(const std::vector<AutoPoint>& points, double beat) {
    if (points.empty()) return 1.0f;
    const auto next = std::upper_bound(points.begin(), points.end(), beat,
                                       [](double at, const AutoPoint& p) { return at < p.beat; });
    if (next == points.begin()) return static_cast<float>(points.front().value);
    const AutoPoint& from = *(next - 1);
    if (next == points.end()) return static_cast<float>(from.value);
    const double t = (beat - from.beat) / (next->beat - from.beat);
    const double a = std::sqrt(from.value), level = a + (std::sqrt(next->value) - a) * t;
    return static_cast<float>(level * level);
}

}  // namespace dropa
