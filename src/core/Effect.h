#pragma once
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "PluginRef.h"

namespace dropa {

constexpr std::size_t kMaxInserts = 8;  // 1本の列に差せる数
constexpr std::size_t kMaxSends = 4;    // 送り先の数

// 差した VST3 のエフェクト1つ。plugin が指定と状態を持つ
struct Effect {
    int id = 0;
    bool on = true;
    std::shared_ptr<const PluginRef> plugin{};
    bool operator==(const Effect& o) const { return id == o.id && on == o.on && plugin == o.plugin; }
};

// 送り先。各トラックから分けた音をまとめてエフェクトにかけ、level の大きさで本線に返す
struct SendBus {
    int id = 0;
    double level = 1.0;
    std::vector<Effect> inserts{};
};

// 同梱の Gain(src/effects/gain)。場所はファイル名だけを曲に残し、読み込む時に同梱の場所から探す
constexpr const char* kGainFile = "DropaGain.vst3";
constexpr const char* kGainClassId = "219E7C3BD4586F4A9E12C4A721F5B08D";  // Windows の並び

// value は つまみの位置(0〜1、真ん中が 0 dB)
inline PluginRef gainPlugin(double value = 0.5) {
    // 土台の状態の形: 目印、つまみの数、値(Gain、Bypass)
    const unsigned head[2] = {0x58465044u, 2u};
    const double values[2] = {value, 0.0};
    std::string state(sizeof(head) + sizeof(values), '\0');
    std::memcpy(state.data(), head, sizeof(head));
    std::memcpy(state.data() + sizeof(head), values, sizeof(values));
    PluginRef plugin{kGainFile, kGainClassId, "Dropa Gain"};
    plugin.component = std::make_shared<const std::string>(std::move(state));
    plugin.effect = true;
    return plugin;
}

}  // namespace dropa
