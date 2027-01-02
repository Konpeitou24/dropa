#include "Comp76Art.h"

#include "../blend/RackArt.h"

namespace dropa::fx::comp76 {
namespace {

using hw::Rgb;
using hw::box;
using hw::noise;
using hw::smooth;

constexpr hw::Seat kSeats[] = {{100, 96, 38}, {228, 96, 38}, {330, 50, 16}, {330, 128, 16}};
constexpr hw::Well kWells[] = {{408, 70, 7, 46, 3, 0.8f}, {408, 135, 7, 12, 3, 0.8f}, {616, 70, 7, 46, 3, 0.8f}};

// 黒いちぢみ塗装。細かい凹凸に左上から光が当たる
Rgb plate(float y, float px, float py) {
    Rgb c;
    const float bump = noise(px * 0.62f, py * 0.62f) - noise((px + 1.2f) * 0.62f, (py + 1.2f) * 0.62f);
    c = Rgb{0.088f, 0.090f, 0.100f} * (1.0f + 0.10f * (noise(px * 0.23f, py * 0.23f) - 0.5f)) + Rgb{1, 1, 1} * (bump * 0.075f);
    c = c * (1.14f - 0.30f * smooth(0, 170, y));
    return c;
}

// 針のメーターの黒い枠
Rgb bezel(Rgb c, float x, float y, float u) {
    const float mx = x - 512, my = y - 60, outer = box(mx, my, 87, 46, 9);
    if (outer < 6) {
        c = c * (1.0f - 0.45f * std::exp(-std::pow(box(mx - 2, my - 4, 87, 46, 9) / 3.5f, 2.0f)) * (outer > 0 ? 1.0f : 0.0f));
        Rgb body = Rgb{0.060f, 0.062f, 0.070f} + Rgb{1, 1, 1} * (0.13f * smooth(10, -46, my) * smooth(-7, 0, outer) - 0.02f);
        body = body + Rgb{1, 1, 1} * (0.30f * std::exp(-std::pow((outer + 1.2f) / 0.8f, 2.0f)) * smooth(20, -46, my));
        const float lip = box(mx, my, 80, 40, 6);  // ガラスを押さえる銀の縁
        const Rgb chrome = Rgb{0.62f, 0.64f, 0.68f} * (1.0f - 0.45f * std::sin(my * 0.07f + mx * 0.02f));
        body = mix(body, chrome, (1.3f - std::abs(lip)) * u);
        c = mix(c, body, 0.5f - outer * u);
        for (float sx : {-82.5f, 82.5f})
            for (float sy : {-41.0f, 41.0f}) stud(c, mx - sx, my - sy, sx * 0.01f + sy * 0.03f, u);
    }
    return c;
}

Rgb shade(float x, float y, float px, float py, float u) {
    Rgb c = hw::ears(blend::shadeEdges(plate(y, px, py), x, y), x, y, u);
    c = hw::seats(bezel(c, x, y, u), kSeats, static_cast<int>(std::size(kSeats)), x, y, u);
    c = hw::wells(c, kWells, static_cast<int>(std::size(kWells)), x, y, u);
    // 針のメーターの面: 紙の色に、下の電球のあたたかい光と、枠の内側の影
    const float mx = x - 512, my = y - 60, face = box(mx, my, 78, 38, 5);
    if (face < 1) {
        Rgb paper = Rgb{0.91f, 0.87f, 0.74f} * (1.0f + 0.03f * (noise(px * 0.8f, py * 0.8f) - 0.5f));
        paper = hw::mix(paper, Rgb{1.0f, 0.80f, 0.46f}, 0.62f * std::exp(-(mx * mx / 5200.0f + (my - 42) * (my - 42) / 900.0f)));
        paper = paper * (1.0f - 0.16f * std::hypot(mx / 78, my / 38) * std::hypot(mx / 78, my / 38));
        paper = paper * (1.0f - 0.42f * std::exp(-(my + 38) / 5.0f) - 0.2f * std::exp(-(mx + 78) / 4.0f));
        c = hw::mix(c, paper, 0.5f - face * u);
    }
    return c;
}

}  // namespace

hw::Picture paintFace(int width, int height, float u, float left, float top) {
    return hw::paint(width, height, u, left, top, [u](float x, float y, float px, float py) {
        return y < blend::kRackTop ? shade(x, y, px, py, u) : blend::shadeRack(x, y, px, py, u, false);
    });
}

}  // namespace dropa::fx::comp76
