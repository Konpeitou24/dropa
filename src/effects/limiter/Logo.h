#pragma once
// logo.svg と同じ形(線の集まり)。形を変える時は両方を直す
#include "../common/Canvas.h"

namespace dropa::fx::limiter {

// x, y は左上、scale は SVG の 1 目盛りの大きさ。bypass の時は色を落とす
inline void drawLogo(Canvas& c, float x, float y, float scale, bool bypass) {
    struct Stroke {
        unsigned rgb;
        float width;
        int count;
        float points[18];
    };
    static const Stroke strokes[] = {
        {0x46f0e0, 4.0f, 2, {3.0f, 21.0f, 3.0f, 13.0f}},
        {0x46f0e0, 4.0f, 2, {9.0f, 21.0f, 9.0f, 10.0f}},
        {0x46f0e0, 4.0f, 2, {15.0f, 21.0f, 15.0f, 15.0f}},
        {0x46f0e0, 4.0f, 2, {21.0f, 21.0f, 21.0f, 10.0f}},
        {0xff5f7e, 4.0f, 2, {9.0f, 5.5f, 9.0f, 3.0f}},
        {0xff5f7e, 4.0f, 2, {21.0f, 5.5f, 21.0f, 5.0f}},
        {0xeef1ff, 1.4f, 2, {0.0f, 8.0f, 24.0f, 8.0f}},
        {0xeef1ff, 2.0f, 9, {34.0f, 5.0f, 39.0f, 5.0f, 42.5f, 7.0f, 44.0f, 10.0f, 44.0f, 14.0f, 42.5f, 17.0f, 39.0f, 19.0f, 34.0f, 19.0f, 34.0f, 5.0f}},
        {0xeef1ff, 2.0f, 7, {48.5f, 19.0f, 48.5f, 5.0f, 54.5f, 5.0f, 57.5f, 7.0f, 57.5f, 10.0f, 54.5f, 12.0f, 48.5f, 12.0f}},
        {0xeef1ff, 2.0f, 2, {53.0f, 12.0f, 57.5f, 19.0f}},
        {0xeef1ff, 2.0f, 9, {65.0f, 5.0f, 69.0f, 5.0f, 72.0f, 8.0f, 72.0f, 16.0f, 69.0f, 19.0f, 65.0f, 19.0f, 62.0f, 16.0f, 62.0f, 8.0f, 65.0f, 5.0f}},
        {0xeef1ff, 2.0f, 7, {76.5f, 19.0f, 76.5f, 5.0f, 82.5f, 5.0f, 85.5f, 7.0f, 85.5f, 11.0f, 82.5f, 13.0f, 76.5f, 13.0f}},
        {0xeef1ff, 2.0f, 3, {90.0f, 19.0f, 95.0f, 5.0f, 100.0f, 19.0f}},
        {0xeef1ff, 2.0f, 2, {92.0f, 14.0f, 98.0f, 14.0f}},
        {0x9aa0c4, 2.0f, 3, {109.5f, 5.0f, 109.5f, 19.0f, 117.5f, 19.0f}},
        {0x9aa0c4, 2.0f, 2, {122.0f, 5.0f, 122.0f, 19.0f}},
        {0x9aa0c4, 2.0f, 5, {126.5f, 19.0f, 126.5f, 5.0f, 132.0f, 13.0f, 137.5f, 5.0f, 137.5f, 19.0f}},
        {0x9aa0c4, 2.0f, 2, {142.0f, 5.0f, 142.0f, 19.0f}},
        {0x9aa0c4, 2.0f, 2, {146.5f, 5.0f, 156.5f, 5.0f}},
        {0x9aa0c4, 2.0f, 2, {151.5f, 5.0f, 151.5f, 19.0f}},
        {0x9aa0c4, 2.0f, 4, {169.0f, 5.0f, 161.0f, 5.0f, 161.0f, 19.0f, 169.0f, 19.0f}},
        {0x9aa0c4, 2.0f, 2, {161.0f, 12.0f, 167.5f, 12.0f}},
        {0x9aa0c4, 2.0f, 7, {173.5f, 19.0f, 173.5f, 5.0f, 179.5f, 5.0f, 182.5f, 7.0f, 182.5f, 10.0f, 179.5f, 12.0f, 173.5f, 12.0f}},
        {0x9aa0c4, 2.0f, 2, {178.0f, 12.0f, 182.5f, 19.0f}},
    };
    for (const Stroke& s : strokes) {
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < s.count; ++i)
            line.push_back(D2D1::Point2F(x + (s.points[i * 2] + 2.0f) * scale, y + s.points[i * 2 + 1] * scale));
        const bool lit = s.rgb == 0x46f0e0 || s.rgb == 0xff5f7e;
        c.curve(line, Color{bypass && lit ? 0x737a99u : s.rgb}, s.width * scale);
    }
}

}  // namespace dropa::fx::limiter
