#pragma once
// EQ の画面の配置と色。大きさは 860x520 を基準にした比で決める
#include <algorithm>
#include <cmath>

#include "../common/Canvas.h"
#include "EqParams.h"

namespace dropa::fx::eq {

constexpr float kRange = 24.0f;  // グラフの上下の dB

inline const Color kBack{0x1b2027}, kScreen{0x12161c}, kCard{0x262c35}, kPressed{0x3a424e}, kText{0xe4e8ee}, kDim{0x828b98};
inline const Color kSignal{0xb9c4d1}, kTrack{0x2c333d}, kAccent{0x4fc3e8}, kOver{0xe5676b};
inline const Color kBandColors[8] = {{0x4fc3e8}, {0xe8a84f}, {0xe0666a}, {0x8fd08a}, {0xc58ae0}, {0xe5d36a}, {0x8a9cf0}, {0x5fd6bd}};

inline Color bandColor(int band, float alpha = 1.0f) { return {kBandColors[band % 8].rgb, alpha}; }
// 形の一覧の中身。1段目は山と棚とノッチ、2段目と3段目はカットの切れ方
struct Shape {
    int type, slope, column, row;
};
inline constexpr Shape kShapes[] = {
    {kBell, kAnalog, 0, 0},     {kLowShelf, kAnalog, 1, 0}, {kHighShelf, kAnalog, 2, 0}, {kNotch, kAnalog, 3, 0},
    {kLowCut, kAnalog, 0, 1},   {kLowCut, kDb12, 1, 1},     {kLowCut, kDb24, 2, 1},      {kLowCut, kDb48, 3, 1},
    {kLowCut, kBrick, 4, 1},    {kHighCut, kAnalog, 0, 2},  {kHighCut, kDb12, 1, 2},     {kHighCut, kDb24, 2, 2},
    {kHighCut, kDb48, 3, 2},    {kHighCut, kBrick, 4, 2}};
constexpr int kShapeCount = static_cast<int>(sizeof(kShapes) / sizeof(kShapes[0]));

inline bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
inline D2D1_RECT_F box(float x, float y, float w, float h) { return D2D1::RectF(x, y, x + w, y + h); }

// 点のそばに出す設定の板
struct CardLayout {
    D2D1_RECT_F all, shape, channels[kChannels], remove, values[3];
    CardLayout(float left, float top, float u) {
        all = box(left, top, 240 * u, 92 * u);
        shape = box(left + 8 * u, top + 8 * u, 38 * u, 26 * u);
        for (int i = 0; i < kChannels; ++i) channels[i] = box(left + (54 + 28 * i) * u, top + 8 * u, 27 * u, 26 * u);
        remove = box(left + 206 * u, top + 8 * u, 26 * u, 26 * u);
        for (int i = 0; i < 3; ++i) values[i] = box(left + (8 + 76 * i) * u, top + 42 * u, 72 * u, 42 * u);
    }
};

struct Layout {
    float unit;
    D2D1_RECT_F graph, screen, rates[kOversamples], bypass, in, out, inPeak, outPeak, gain;
    Layout(float w, float h) {
        unit = (std::min)(w / 860.0f, h / 520.0f);
        const float u = unit, pad = 12 * u, side = 108 * u;
        graph = D2D1::RectF(pad, 46 * u, w - pad * 2 - side, h - pad);
        screen = D2D1::RectF(graph.left, graph.top, graph.right - 30 * u, graph.bottom - 20 * u);
        const float left = w - pad - side;
        for (int i = 0; i < kOversamples; ++i) rates[i] = box(w - pad - (kOversamples - i) * 30 * u, 13 * u, 28 * u, 22 * u);
        inPeak = box(left, graph.top, 50 * u, 18 * u);
        outPeak = box(left + 58 * u, graph.top, 50 * u, 18 * u);
        const float top = graph.top + 24 * u, bottom = graph.bottom - 74 * u;
        in = D2D1::RectF(left + 14 * u, top, left + 36 * u, bottom);
        out = D2D1::RectF(left + 72 * u, top, left + 94 * u, bottom);
        gain = box(left + 58 * u, bottom + 20 * u, 50 * u, 18 * u);
        bypass = box(left, graph.bottom - 28 * u, side, 28 * u);
    }
    float x(double hz) const { return screen.left + static_cast<float>(freqValue(hz)) * (screen.right - screen.left); }
    double hz(float px) const {
        const double t = (px - screen.left) / (screen.right - screen.left);
        return freqHz((std::max)(0.0, (std::min)(1.0, t)));
    }
    float y(double db) const {
        return (screen.top + screen.bottom) / 2 - static_cast<float>(db) / kRange * (screen.bottom - screen.top) / 2;
    }
    double db(float py) const {
        const double half = (screen.bottom - screen.top) / 2;
        return (std::max)(-kRange, (std::min)(kRange, static_cast<float>(((screen.top + screen.bottom) / 2 - py) / half * kRange)));
    }
    // 点の上か下の空いている方に置く
    CardLayout card(float px, float py) const {
        const float w = 240 * unit, h = 92 * unit, gap = 22 * unit;
        const float left = (std::max)(screen.left + 4 * unit, (std::min)(screen.right - w - 4 * unit, px - w / 2));
        const float top = py - gap - h >= screen.top ? py - gap - h : py + gap;
        return CardLayout(left, top, unit);
    }
    // 形の一覧
    D2D1_RECT_F choices(float px, float py) const {
        const float w = (44 * 5 + 8) * unit, h = (36 * 3 + 8) * unit, gap = 16 * unit;
        const float left = (std::max)(screen.left, (std::min)(screen.right - w, px - w / 2));
        float top = py - gap - h >= screen.top ? py - gap - h : py + gap;
        top = (std::max)(screen.top, (std::min)(screen.bottom - h, top));
        return box(left, top, w, h);
    }
    D2D1_RECT_F choice(const D2D1_RECT_F& list, int i) const {
        return box(list.left + (6 + 44 * kShapes[i].column) * unit, list.top + (6 + 36 * kShapes[i].row) * unit, 40 * unit, 32 * unit);
    }
};

}  // namespace dropa::fx::eq
