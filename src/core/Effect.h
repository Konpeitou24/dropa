#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace dropa {

constexpr std::size_t kMaxInserts = 8;  // 1本の列に差せる数
constexpr std::size_t kMaxSends = 4;    // 送り先の数

// 差したエフェクト1つ。values はつまみの位置(0〜1)で、意味は種類ごとに違う
//   eq:     低音, 中音, 高音, 中音の高さ
//   comp:   しきい値, 比率, 速さ, 持ち上げ
//   delay:  間隔, くり返し, 混ぜる量, 左右に振るか
//   reverb: 広さ, こもり, 混ぜる量, 左右に広げるか
struct Effect {
    int id = 0;
    std::string type;
    bool on = true;
    std::array<double, 4> values{};
    bool operator==(const Effect& o) const { return id == o.id && type == o.type && on == o.on && values == o.values; }
};

// 送り先。各トラックから分けた音をまとめてエフェクトにかけ、level の大きさで本線に返す
struct SendBus {
    int id = 0;
    double level = 1.0;
    std::vector<Effect> inserts{};
};

// 知らない種類なら false。values には差した時の値が入る
inline bool effectDefaults(const std::string& type, std::array<double, 4>& values) {
    if (type == "eq") values = {0.5, 0.5, 0.5, 0.5};
    else if (type == "comp") values = {0.65, 0.4, 0.3, 0.2};
    else if (type == "delay") values = {0.6, 0.35, 0.25, 1.0};
    else if (type == "reverb") values = {0.55, 0.5, 0.25, 1.0};
    else return false;
    return true;
}

}  // namespace dropa
