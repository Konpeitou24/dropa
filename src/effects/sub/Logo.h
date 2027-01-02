#pragma once
// 名前だけのロゴ(線の集まり)。字形はほかの Dropa のエフェクトと同じ
#include "../common/Canvas.h"

namespace dropa::fx::sub {

// x, y は左上、scale は字の 1 目盛りの大きさ
inline void drawLogo(Canvas& c, float x, float y, float scale) {
    struct Stroke {
        unsigned rgb;
        int count;
        float points[20];
    };
    static const Stroke strokes[] = {
        {0xd9dce1, 9, {0, 5, 5, 5, 8.5f, 7, 10, 10, 10, 14, 8.5f, 17, 5, 19, 0, 19, 0, 5}},
        {0xd9dce1, 7, {14.5f, 19, 14.5f, 5, 20.5f, 5, 23.5f, 7, 23.5f, 10, 20.5f, 12, 14.5f, 12}},
        {0xd9dce1, 2, {19, 12, 23.5f, 19}},
        {0xd9dce1, 9, {31, 5, 35, 5, 38, 8, 38, 16, 35, 19, 31, 19, 28, 16, 28, 8, 31, 5}},
        {0xd9dce1, 7, {42.5f, 19, 42.5f, 5, 48.5f, 5, 51.5f, 7, 51.5f, 11, 48.5f, 13, 42.5f, 13}},
        {0xd9dce1, 3, {56, 19, 61, 5, 66, 19}},
        {0xd9dce1, 2, {58, 14, 64, 14}},
        {0x8a8f96, 10, {85.5f, 7, 83.5f, 5, 78.5f, 5, 76, 7.5f, 76, 9.5f, 85.5f, 14.5f, 85.5f, 16.5f, 83, 19, 78, 19, 76, 17}},
        {0x8a8f96, 6, {90, 5, 90, 16, 93, 19, 97, 19, 100, 16, 100, 5}},
        {0x8a8f96, 10, {105, 12, 111, 12, 114, 14, 114, 17, 111, 19, 105, 19, 105, 5, 110.5f, 5, 113, 7, 113, 10}},
        {0x8a8f96, 2, {113, 10, 111, 12}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + s.points[i * 2] * scale, y + s.points[i * 2 + 1] * scale));
        c.curve(line, Color{s.rgb}, 2.0f * scale);
    }
}

}  // namespace dropa::fx::sub
