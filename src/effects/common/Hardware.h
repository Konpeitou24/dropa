#pragma once
// 機材らしい画面を1画素ずつ塗る道具(地金、ネジ、くぼみ、削った筋、つまみ、ランプ)。描画の API には依存しない
#include <algorithm>
#include <cmath>
#include <vector>

namespace dropa::fx::hw {

struct Picture {
    int width = 0, height = 0;
    std::vector<unsigned> pixels;  // 乗算済みの BGRA
};
enum class Cap { Big, Small, Lower };
struct Segment {
    float x1, y1, x2, y2;  // 削った筋
};
struct Seat {
    float x, y, r;  // つまみの座
};
struct Well {
    float x, y, hw, hh, r, depth;  // くぼみ(中心と半幅)
};

struct Rgb {
    float r, g, b;
};
inline Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
inline Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
inline Rgb mix(Rgb a, Rgb b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return a * (1 - t) + b * t;
}
inline float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline float hash(int x, int y) {
    unsigned n = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xffff) / 65535.0f;
}
inline float noise(float x, float y) {
    const float ix = std::floor(x), iy = std::floor(y);
    const float fx = smooth(0, 1, x - ix), fy = smooth(0, 1, y - iy);
    const int i = static_cast<int>(ix), j = static_cast<int>(iy);
    const float a = hash(i, j) + (hash(i + 1, j) - hash(i, j)) * fx;
    const float b = hash(i, j + 1) + (hash(i + 1, j + 1) - hash(i, j + 1)) * fx;
    return a + (b - a) * fy;
}
inline float box(float x, float y, float hw, float hh, float r) {
    const float qx = std::abs(x) - hw + r, qy = std::abs(y) - hh + r;
    return std::hypot((std::max)(qx, 0.0f), (std::max)(qy, 0.0f)) + (std::min)((std::max)(qx, qy), 0.0f) - r;
}
inline unsigned pack(Rgb c, float alpha) {
    const auto byte = [alpha](float v) { return static_cast<unsigned>(std::clamp(v, 0.0f, 1.0f) * alpha * 255.0f + 0.5f); };
    return static_cast<unsigned>(alpha * 255.0f + 0.5f) << 24 | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
}

// 座標は 710 幅の面の上のもの。px、py は画素、u は 1 単位の画素数
Rgb engrave(Rgb under, const Segment* wires, int count, float x, float y, float px, float py, float u);
Rgb seats(Rgb c, const Seat* list, int count, float x, float y, float u);
Rgb wells(Rgb c, const Well* list, int count, float x, float y, float u);
Rgb ears(Rgb c, float x, float y, float u);  // ラックの両端の磨いた板と、段の境目
void stud(Rgb& c, float dx, float dy, float slant, float u);
void screws(Rgb& c, float x, float y, float u);

// 面を塗る。shade は (x, y, px, py) の地の色。left、top は窓の中で面の原点を置く位置(画素)
template <class Shade>
Picture paint(int width, int height, float u, float left, float top, Shade shade) {
    Picture out{width, height, std::vector<unsigned>(static_cast<std::size_t>(width) * height)};
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            const float px = i + 0.5f, py = j + 0.5f;
            const float x = (px - left) / u, y = (py - top) / u;
            Rgb c = shade(x, y, px, py);
            screws(c, x, y, u);
            // 面全体を左上の窓の光でそろえ、ざらつきで段差(帯状の縞)を消す
            c = c * std::clamp(1.17f - 0.30f * std::hypot((px / width - 0.18f) * 0.8f, py / height + 0.1f), 0.84f, 1.14f);
            c = c + Rgb{1, 1, 1} * ((hash(i, j) - 0.5f) * 0.012f);
            out.pixels[static_cast<std::size_t>(j) * width + i] = pack(c, 1.0f);
        }
    }
    return out;
}

// つまみ1つ。radius は胴の半径(画素)、value は 0〜1。dim は触れない時の暗さ
Picture paintKnob(float radius, double value, Cap cap, bool dim);
// OVER のランプ。radius はガラスの半径(画素)
Picture paintLamp(float radius, bool lit);

}  // namespace dropa::fx::hw
