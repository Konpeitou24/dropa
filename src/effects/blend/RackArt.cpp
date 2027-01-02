#include "RackArt.h"

namespace dropa::fx::blend {
namespace {

using hw::Rgb;
using hw::box;
using hw::mix;
using hw::noise;
using hw::smooth;

// 削った筋の通り道。IN から一列に進み、MIX でもう片方の音と混ざる
constexpr hw::Segment kPath[] = {
    {77, 228, 139, 228},  {181, 228, 215, 228}, {257, 228, 287, 228}, {329, 228, 359, 228},
    {401, 228, 425, 228}, {473, 228, 480, 228}, {508, 228, 515, 228}};
// もう片方の音: 上のコンプへ行って戻る筋
constexpr hw::Segment kViaComp[] = {{104, 228, 104, 172}, {380, 172, 380, 207}};
// この段だけの時は、何も掛けない音がそのまま上を回る
constexpr hw::Segment kViaDry[] = {{104, 228, 104, 190}, {104, 190, 380, 190}, {380, 190, 380, 207}};

constexpr hw::Seat kSeats[] = {{380, 228, 21}, {160, 228, 21}, {236, 228, 21}, {308, 228, 21}, {448, 228, 23}, {70, 228, 7}};
constexpr hw::Well kWells[] = {{572, 228, 54, 26, 4, 1.0f}, {494, 230, 15, 13, 3, 0.8f}};
constexpr hw::Well kBypassWell[] = {{49, 185, 8, 8, 3, 0.8f}};

// 青い染め金属のヘアライン。斜めに照り返しが走る
Rgb plate(float x, float y, float px, float py) {
    Rgb c;
    const float hair = noise(px * 0.012f, py * 1.25f) - 0.5f + (noise(px * 0.07f, py * 2.6f) - 0.5f) * 0.6f;
    const float sweep = std::exp(-std::pow((x - (y - 170) * 1.1f - 190) / 85.0f, 2.0f)) +
                        0.6f * std::exp(-std::pow((x - (y - 170) * 1.1f - 600) / 45.0f, 2.0f));
    c = Rgb{0.150f, 0.240f, 0.305f} * (1.0f + 0.34f * hair) + Rgb{0.105f, 0.135f, 0.155f} * sweep;
    c = c * (1.10f - 0.24f * smooth(170, 290, y));
    return c;
}

// 計器をまとめる金属の板
Rgb meterPlate(Rgb c, float x, float y, float px, float py, float u) {
    const float lx = x - 591, ly = y - 229, plate_ = box(lx, ly, 77, 33, 6);
    if (plate_ < 6) {
        c = c * (1.0f - 0.45f * std::exp(-std::pow(box(lx - 2, ly - 4, 77, 33, 6) / 3.5f, 2.0f)) * (plate_ > 0 ? 1.0f : 0.0f));
        Rgb metal = Rgb{0.30f, 0.31f, 0.34f} * (1.0f + 0.30f * (noise(px * 0.015f, py * 1.3f) - 0.5f) - 0.35f * smooth(-33, 33, ly));
        metal = metal + Rgb{1, 1, 1} * (0.35f * std::exp(-std::pow((plate_ + 1.1f) / 0.8f, 2.0f)) * smooth(20, -33, ly));
        metal = metal * (1.0f - 0.5f * std::exp(-std::pow((plate_ + 1.1f) / 0.8f, 2.0f)) * smooth(-10, 33, ly));
        c = mix(c, metal, 0.5f - plate_ * u);
        for (float sx : {-73.0f, 73.0f})
            for (float sy : {-29.0f, 29.0f}) stud(c, lx - sx, ly - sy, sx * 0.03f - sy * 0.02f, u);
    }
    return c;
}

}  // namespace

Rgb shadeEdges(Rgb c, float x, float y) {
    // 左右のラックの耳
    if (x < 36 || x > 674) {
        c = c * 0.86f;
    }
    c = c + Rgb{1, 1, 1} * (0.10f * std::exp(-std::pow((x - 37.5f) / 0.8f, 2.0f)) + 0.10f * std::exp(-std::pow((x - 675.5f) / 0.8f, 2.0f)));
    c = c * (1.0f - 0.55f * std::exp(-std::pow((x - 36.0f) / 0.9f, 2.0f)) - 0.55f * std::exp(-std::pow((x - 674.0f) / 0.9f, 2.0f)));
    // 段の境目: 上の板の影が下の板に落ちる
    c = c * (1.0f - 0.9f * std::exp(-std::pow((y - 170.0f) / 1.3f, 2.0f)));
    if (y > 170) c = c * (1.0f - 0.35f * std::exp(-(y - 170.0f) / 5.0f));
    c = c + Rgb{1, 1, 1} * (0.16f * std::exp(-std::pow((y - 172.4f) / 0.8f, 2.0f)) + 0.12f * std::exp(-std::pow((y - 167.6f) / 0.7f, 2.0f)) +
                            0.14f * std::exp(-std::pow((y - 1.0f) / 0.9f, 2.0f)));
    return c;
}

Rgb shadeRack(float x, float y, float px, float py, float u, bool alone) {
    Rgb c = shadeEdges(plate(x, y, px, py), x, y);
    c = hw::engrave(c, kPath, static_cast<int>(std::size(kPath)), x, y, px, py, u);
    c = alone ? hw::engrave(c, kViaDry, static_cast<int>(std::size(kViaDry)), x, y, px, py, u)
              : hw::engrave(c, kViaComp, static_cast<int>(std::size(kViaComp)), x, y, px, py, u);
    c = meterPlate(hw::ears(c, x, y, u), x, y, px, py, u);
    c = hw::seats(c, kSeats, static_cast<int>(std::size(kSeats)), x, y, u);
    c = hw::wells(c, kWells, static_cast<int>(std::size(kWells)), x, y, u);
    return alone ? hw::wells(c, kBypassWell, 1, x, y, u) : c;
}

}  // namespace dropa::fx::blend
