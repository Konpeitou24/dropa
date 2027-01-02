#pragma once
// 名前だけのロゴ(線の集まり)。字形はほかの Dropa のエフェクトと同じ
#include "../common/Canvas.h"

namespace dropa::fx::comp76 {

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
        // 76
        {0x8a8f96, 3, {76, 5, 86, 5, 79.5f, 19}},
        {0x8a8f96, 10, {99, 6, 97, 5, 94, 5, 90.5f, 10, 90.5f, 16, 93, 19, 97, 19, 99.5f, 16.5f, 99.5f, 14, 97, 12}},
        {0x8a8f96, 2, {97, 12, 91, 12}},
        // COMP
        {0x8a8f96, 8, {121, 7, 118.5f, 5, 113.5f, 5, 111, 8, 111, 16, 113.5f, 19, 118.5f, 19, 121, 17}},
        {0x8a8f96, 9, {128.5f, 5, 132.5f, 5, 135.5f, 8, 135.5f, 16, 132.5f, 19, 128.5f, 19, 125.5f, 16, 125.5f, 8, 128.5f, 5}},
        {0x8a8f96, 5, {140, 19, 140, 5, 146, 13, 152, 5, 152, 19}},
        {0x8a8f96, 7, {156.5f, 19, 156.5f, 5, 162.5f, 5, 165.5f, 7, 165.5f, 11, 162.5f, 13, 156.5f, 13}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + s.points[i * 2] * scale, y + s.points[i * 2 + 1] * scale));
        c.curve(line, Color{s.rgb}, 2.0f * scale);
    }
}

// 下の段の名前。DROPA は上と同じ字を使う
inline void drawBlendLogo(Canvas& c, float x, float y, float scale) {
    struct Stroke {
        bool dropa;
        int count;
        float points[20];
    };
    static const Stroke strokes[] = {
        {true, 9, {0, 5, 5, 5, 8.5f, 7, 10, 10, 10, 14, 8.5f, 17, 5, 19, 0, 19, 0, 5}},
        {true, 7, {14.5f, 19, 14.5f, 5, 20.5f, 5, 23.5f, 7, 23.5f, 10, 20.5f, 12, 14.5f, 12}},
        {true, 2, {19, 12, 23.5f, 19}},
        {true, 9, {31, 5, 35, 5, 38, 8, 38, 16, 35, 19, 31, 19, 28, 16, 28, 8, 31, 5}},
        {true, 7, {42.5f, 19, 42.5f, 5, 48.5f, 5, 51.5f, 7, 51.5f, 11, 48.5f, 13, 42.5f, 13}},
        {true, 3, {56, 19, 61, 5, 66, 19}},
        {true, 2, {58, 14, 64, 14}},
        // BLEND
        {false, 10, {76, 12, 76, 5, 82, 5, 84.5f, 7, 84.5f, 10, 82, 12, 85.5f, 14, 85.5f, 17, 83, 19, 76, 19}},
        {false, 3, {76, 19, 76, 12, 82, 12}},
        {false, 3, {90, 5, 90, 19, 98, 19}},
        {false, 4, {111, 5, 103, 5, 103, 19, 111, 19}},
        {false, 2, {103, 12, 109, 12}},
        {false, 4, {116, 19, 116, 5, 126, 19, 126, 5}},
        {false, 7, {131.5f, 5, 136.5f, 5, 141, 9, 141, 15, 136.5f, 19, 131.5f, 19, 131.5f, 5}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + s.points[i * 2] * scale, y + s.points[i * 2 + 1] * scale));
        c.curve(line, Color{s.dropa ? 0xe4e8ecu : 0xa9bac6u}, 2.0f * scale);
    }
}

}  // namespace dropa::fx::comp76
