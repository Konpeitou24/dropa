#pragma once
// EQ の画面の配置と色。大きさは 860x520 を基準にした比で決める
#include <algorithm>
#include <cmath>

#include "../common/Canvas.h"
#include "EqParams.h"

namespace dropa::fx::eq {

inline const Color kBack{0x161a22}, kDeep{0x0c0e13}, kCard{0x222834}, kPressed{0x39414f}, kText{0xf1f4f9}, kDim{0x7b8496};
inline const Color kSignal{0x9fb6e8}, kTrack{0x2a3040}, kAccent{0x5cc8ff}, kAccent2{0x8b7cff}, kOver{0xff6b78}, kWhite{0xffffff};
inline const Color kBandColors[8] = {{0x4fc3e8}, {0xe8a84f}, {0xe0666a}, {0x8fd08a}, {0xc58ae0}, {0xe5d36a}, {0x8a9cf0}, {0x5fd6bd}};

inline Color bandColor(int band, float alpha = 1.0f) { return {kBandColors[band % 8].rgb, alpha}; }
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
    float unit, range = 6.0f;  // range はグラフの上下の dB
    D2D1_RECT_F scale, graph, screen, rates[kOversamples], bypass, over, in, out, inPeak, outPeak, gain;
    Layout(float w, float h) {
        unit = (std::min)(w / 860.0f, h / 520.0f);
        const float u = unit, pad = 14 * u, side = 84 * u;
        graph = D2D1::RectF(0.0f, 48 * u, w - side, h);
        screen = D2D1::RectF(0.0f, graph.top + 6 * u, graph.right - 36 * u, h - 22 * u);
        scale = D2D1::RectF(screen.right, screen.top, graph.right, screen.bottom);
        const float left = w - side + 6 * u;
        for (int i = 0; i < kOversamples; ++i) rates[i] = box(w - pad - (kOversamples - i) * 38 * u, 10 * u, 38 * u, 28 * u);
        over = box(left + 2 * u, graph.top + 6 * u, 68 * u, 22 * u);
        inPeak = box(left, graph.top + 34 * u, 32 * u, 16 * u);
        outPeak = box(left + 38 * u, graph.top + 34 * u, 32 * u, 16 * u);
        const float top = graph.top + 56 * u, bottom = h - 90 * u;
        in = box(left + 7 * u, top, 18 * u, bottom - top);
        out = box(left + 45 * u, top, 18 * u, bottom - top);
        gain = box(left + 23 * u, bottom + 22 * u, 62 * u, 18 * u);
        bypass = box(left, h - pad - 30 * u, 72 * u, 30 * u);
    }
    float x(double hz) const { return screen.left + static_cast<float>(freqValue(hz)) * (screen.right - screen.left); }
    double hz(float px) const {
        const double t = (px - screen.left) / (screen.right - screen.left);
        return freqHz((std::max)(0.0, (std::min)(1.0, t)));
    }
    float y(double db) const {
        return (screen.top + screen.bottom) / 2 - static_cast<float>(db) / range * (screen.bottom - screen.top) / 2;
    }
    double db(float py) const {
        const double half = (screen.bottom - screen.top) / 2;
        return (std::max)(-static_cast<double>(range), (std::min)(static_cast<double>(range), ((screen.top + screen.bottom) / 2 - py) / half * range));
    }
    // 点の上か下の空いている方に置く
    CardLayout card(float px, float py) const {
        const float w = 240 * unit, h = 92 * unit, gap = 22 * unit;
        const float left = (std::max)(screen.left + 4 * unit, (std::min)(screen.right - w - 4 * unit, px - w / 2));
        const float top = py - gap - h >= screen.top ? py - gap - h : py + gap;
        return CardLayout(left, top, unit);
    }

};

}  // namespace dropa::fx::eq
