#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "PluginRef.h"

namespace dropa {

constexpr std::size_t kMaxInserts = 8;  // 1本の列に差せる数
constexpr std::size_t kMaxSends = 4;    // 送り先の数

// 差したエフェクト1つ。values はつまみの位置(0〜1)で、意味は種類ごとに違う
//   gain: 音量(真ん中が 0 dB、端が ±24 dB)
//   vst3: values は使わず、plugin が指定と状態を持つ
struct Effect {
    int id = 0;
    std::string type;
    bool on = true;
    std::array<double, 4> values{};
    std::shared_ptr<const PluginRef> plugin{};
    bool operator==(const Effect& o) const {
        return id == o.id && type == o.type && on == o.on && values == o.values && plugin == o.plugin;
    }
};

constexpr double kGainRange = 24.0;  // Gain の上下の幅(dB)
inline double gainDb(double value) { return (value - 0.5) * 2.0 * kGainRange; }

// 送り先。各トラックから分けた音をまとめてエフェクトにかけ、level の大きさで本線に返す
struct SendBus {
    int id = 0;
    double level = 1.0;
    std::vector<Effect> inserts{};
};

// 知らない種類なら false。values には差した時の値が入る
inline bool effectDefaults(const std::string& type, std::array<double, 4>& values) {
    if (type == "gain") values = {0.5, 0.0, 0.0, 0.0};
    else return false;
    return true;
}

}  // namespace dropa
