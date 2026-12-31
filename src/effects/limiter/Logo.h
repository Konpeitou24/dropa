#pragma once
// logo.svg と同じ形(線の集まり)。形を変える時は両方を直す
#include "../common/Canvas.h"

namespace dropa::fx::limiter {

// x, y は左上、scale は SVG の 1 目盛りの大きさ
inline void drawLogo(Canvas& c, float x, float y, float scale) {
    struct Stroke {
        unsigned rgb;
        float width;
        int count;
        float points[18];
    };
    static const Stroke strokes[] = {
        {0xdedbd3, 2.0f, 9, {0.0f, 5.0f, 5.0f, 5.0f, 8.5f, 7.0f, 10.0f, 10.0f, 10.0f, 14.0f, 8.5f, 17.0f, 5.0f, 19.0f, 0.0f, 19.0f, 0.0f, 5.0f}},
        {0xdedbd3, 2.0f, 7, {14.5f, 19.0f, 14.5f, 5.0f, 20.5f, 5.0f, 23.5f, 7.0f, 23.5f, 10.0f, 20.5f, 12.0f, 14.5f, 12.0f}},
        {0xdedbd3, 2.0f, 2, {19.0f, 12.0f, 23.5f, 19.0f}},
        {0xdedbd3, 2.0f, 9, {31.0f, 5.0f, 35.0f, 5.0f, 38.0f, 8.0f, 38.0f, 16.0f, 35.0f, 19.0f, 31.0f, 19.0f, 28.0f, 16.0f, 28.0f, 8.0f, 31.0f, 5.0f}},
        {0xdedbd3, 2.0f, 7, {42.5f, 19.0f, 42.5f, 5.0f, 48.5f, 5.0f, 51.5f, 7.0f, 51.5f, 11.0f, 48.5f, 13.0f, 42.5f, 13.0f}},
        {0xdedbd3, 2.0f, 3, {56.0f, 19.0f, 61.0f, 5.0f, 66.0f, 19.0f}},
        {0xdedbd3, 2.0f, 2, {58.0f, 14.0f, 64.0f, 14.0f}},
        {0x77756f, 2.0f, 3, {75.5f, 5.0f, 75.5f, 19.0f, 83.5f, 19.0f}},
        {0x77756f, 2.0f, 2, {88.0f, 5.0f, 88.0f, 19.0f}},
        {0x77756f, 2.0f, 5, {92.5f, 19.0f, 92.5f, 5.0f, 98.0f, 13.0f, 103.5f, 5.0f, 103.5f, 19.0f}},
        {0x77756f, 2.0f, 2, {108.0f, 5.0f, 108.0f, 19.0f}},
        {0x77756f, 2.0f, 2, {112.5f, 5.0f, 122.5f, 5.0f}},
        {0x77756f, 2.0f, 2, {117.5f, 5.0f, 117.5f, 19.0f}},
        {0x77756f, 2.0f, 4, {135.0f, 5.0f, 127.0f, 5.0f, 127.0f, 19.0f, 135.0f, 19.0f}},
        {0x77756f, 2.0f, 2, {127.0f, 12.0f, 133.5f, 12.0f}},
        {0x77756f, 2.0f, 7, {139.5f, 19.0f, 139.5f, 5.0f, 145.5f, 5.0f, 148.5f, 7.0f, 148.5f, 10.0f, 145.5f, 12.0f, 139.5f, 12.0f}},
        {0x77756f, 2.0f, 2, {144.0f, 12.0f, 148.5f, 19.0f}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + (s.points[i * 2] + 2.0f) * scale, y + s.points[i * 2 + 1] * scale));
        c.curve(line, Color{s.rgb}, s.width * scale);
    }
}

}  // namespace dropa::fx::limiter
