#pragma once
// 名前だけのロゴ(線の集まり)。字形は Dropa Limiter と同じ
#include "../common/Canvas.h"

namespace dropa::fx::eq {

// x, y は左上、scale は SVG の 1 目盛りの大きさ
inline void drawLogo(Canvas& c, float x, float y, float scale) {
    struct Stroke {
        unsigned rgb;
        float width;
        int count;
        float points[18];
    };
    static const Stroke strokes[] = {
        {0xd9dce1, 2.0f, 9, {0.0f, 5.0f, 5.0f, 5.0f, 8.5f, 7.0f, 10.0f, 10.0f, 10.0f, 14.0f, 8.5f, 17.0f, 5.0f, 19.0f, 0.0f, 19.0f, 0.0f, 5.0f}},
        {0xd9dce1, 2.0f, 7, {14.5f, 19.0f, 14.5f, 5.0f, 20.5f, 5.0f, 23.5f, 7.0f, 23.5f, 10.0f, 20.5f, 12.0f, 14.5f, 12.0f}},
        {0xd9dce1, 2.0f, 2, {19.0f, 12.0f, 23.5f, 19.0f}},
        {0xd9dce1, 2.0f, 9, {31.0f, 5.0f, 35.0f, 5.0f, 38.0f, 8.0f, 38.0f, 16.0f, 35.0f, 19.0f, 31.0f, 19.0f, 28.0f, 16.0f, 28.0f, 8.0f, 31.0f, 5.0f}},
        {0xd9dce1, 2.0f, 7, {42.5f, 19.0f, 42.5f, 5.0f, 48.5f, 5.0f, 51.5f, 7.0f, 51.5f, 11.0f, 48.5f, 13.0f, 42.5f, 13.0f}},
        {0xd9dce1, 2.0f, 3, {56.0f, 19.0f, 61.0f, 5.0f, 66.0f, 19.0f}},
        {0xd9dce1, 2.0f, 2, {58.0f, 14.0f, 64.0f, 14.0f}},
        {0x7d828b, 2.0f, 4, {84.0f, 5.0f, 76.0f, 5.0f, 76.0f, 19.0f, 84.0f, 19.0f}},
        {0x7d828b, 2.0f, 2, {76.0f, 12.0f, 82.5f, 12.0f}},
        {0x7d828b, 2.0f, 9, {91.5f, 5.0f, 95.5f, 5.0f, 98.5f, 8.0f, 98.5f, 16.0f, 95.5f, 19.0f, 91.5f, 19.0f, 88.5f, 16.0f, 88.5f, 8.0f, 91.5f, 5.0f}},
        {0x7d828b, 2.0f, 2, {94.0f, 14.0f, 99.5f, 20.0f}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + (s.points[i * 2] + 2.0f) * scale, y + s.points[i * 2 + 1] * scale));
        c.curve(line, Color{s.rgb}, s.width * scale);
    }
}

}  // namespace dropa::fx::eq
