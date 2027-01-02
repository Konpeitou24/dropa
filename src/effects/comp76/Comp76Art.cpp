#include "Comp76Art.h"

#include <algorithm>
#include <cmath>

namespace dropa::fx::comp76 {
namespace {

struct Rgb {
    float r, g, b;
};
Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
Rgb mix(Rgb a, Rgb b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return a * (1 - t) + b * t;
}
float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float hash(int x, int y) {
    unsigned n = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xffff) / 65535.0f;
}
float noise(float x, float y) {
    const float ix = std::floor(x), iy = std::floor(y);
    const float fx = smooth(0, 1, x - ix), fy = smooth(0, 1, y - iy);
    const int i = static_cast<int>(ix), j = static_cast<int>(iy);
    const float a = hash(i, j) + (hash(i + 1, j) - hash(i, j)) * fx;
    const float b = hash(i, j + 1) + (hash(i + 1, j + 1) - hash(i, j + 1)) * fx;
    return a + (b - a) * fy;
}
float box(float x, float y, float hw, float hh, float r) {
    const float qx = std::abs(x) - hw + r, qy = std::abs(y) - hh + r;
    return std::hypot((std::max)(qx, 0.0f), (std::max)(qy, 0.0f)) + (std::min)((std::max)(qx, qy), 0.0f) - r;
}
unsigned pack(Rgb c, float alpha) {
    const auto byte = [alpha](float v) { return static_cast<unsigned>(std::clamp(v, 0.0f, 1.0f) * alpha * 255.0f + 0.5f); };
    return static_cast<unsigned>(alpha * 255.0f + 0.5f) << 24 | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
}

// 塗装を削った筋の通り道(670x370 の座標)。角は丸める
struct Segment {
    float x1, y1, x2, y2;
};
constexpr Segment kWires[] = {
    {77, 228, 139, 228},  {181, 228, 215, 228}, {257, 228, 287, 228}, {329, 228, 359, 228},  // IN からかける前の音が一列に進む
    {104, 228, 104, 172},                                                                    // IN は上のコンプへも分かれる
    {380, 172, 380, 207},                                                                    // コンプを通った音が降りて MIX へ
    {401, 228, 425, 228}, {473, 228, 480, 228}, {508, 228, 515, 228}};                       // 混ざって TRUE OUT へ

float wire(float x, float y) {
    float best = 1e9f;
    for (const Segment& s : kWires) {
        const float dx = s.x2 - s.x1, dy = s.y2 - s.y1;
        const float t = std::clamp(((x - s.x1) * dx + (y - s.y1) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
        best = (std::min)(best, std::hypot(x - s.x1 - dx * t, y - s.y1 - dy * t));
    }
    return best;
}

Rgb plate(float x, float y, float px, float py) {
    Rgb c;
    if (y < 170) {  // 黒いちぢみ塗装。細かい凹凸に左上から光が当たる
        const float bump = noise(px * 0.62f, py * 0.62f) - noise((px + 1.2f) * 0.62f, (py + 1.2f) * 0.62f);
        c = Rgb{0.088f, 0.090f, 0.100f} * (1.0f + 0.10f * (noise(px * 0.23f, py * 0.23f) - 0.5f)) + Rgb{1, 1, 1} * (bump * 0.075f);
        c = c * (1.14f - 0.30f * smooth(0, 170, y));
    } else {  // 青い染め金属のヘアライン。斜めに照り返しが走る
        const float hair = noise(px * 0.012f, py * 1.25f) - 0.5f + (noise(px * 0.07f, py * 2.6f) - 0.5f) * 0.6f;
        const float sweep = std::exp(-std::pow((x - (y - 170) * 1.1f - 190) / 85.0f, 2.0f)) +
                            0.6f * std::exp(-std::pow((x - (y - 170) * 1.1f - 600) / 45.0f, 2.0f));
        c = Rgb{0.150f, 0.240f, 0.305f} * (1.0f + 0.34f * hair) + Rgb{0.105f, 0.135f, 0.155f} * sweep;
        c = c * (1.10f - 0.24f * smooth(170, 290, y));
    }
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

// 削って出た地金。ふちは少しがたつき、左上の段差は陰り、右下の段差は光る
Rgb scrape(Rgb under, float x, float y, float px, float py, float u) {
    const float rough = (noise(x * 0.9f, y * 0.9f) - 0.5f) * 0.9f;
    const float d = wire(x, y) + rough;
    constexpr float half = 2.4f;
    if (d > half + 2) return under;
    const float tilt = (wire(x - 0.7f, y - 0.7f) - wire(x + 0.7f, y + 0.7f)) / 1.4f;  // 正なら右下側
    const float edge = std::exp(-std::pow((d - half - 0.6f) / 0.7f, 2.0f));
    under = under + Rgb{1, 1, 1} * (0.24f * edge * (std::max)(-tilt, 0.0f)) + under * (-0.65f * edge * (std::max)(tilt, 0.0f));
    const float cover = std::clamp((half - d) * u + 0.5f, 0.0f, 1.0f);
    if (cover <= 0) return under;
    const float along = noise((x + y) * 0.07f, (x - y) * 2.3f);  // 刃が引いた斜めの傷
    const float grain = noise(px * 0.9f, py * 0.9f);
    Rgb metal = Rgb{0.66f, 0.67f, 0.69f} * (0.80f + 0.34f * along + 0.14f * (grain - 0.5f));
    metal = metal + Rgb{1, 1, 1} * (0.22f * smooth(0.72f, 0.95f, noise((x + y) * 0.5f, (x - y) * 1.9f)));
    const float inner = smooth(half - 1.3f, half, d);  // 塗装の厚みのぶんの段差
    metal = metal * (1.0f - 0.55f * inner * (std::max)(-tilt, 0.0f)) + Rgb{1, 1, 1} * (0.25f * inner * (std::max)(tilt, 0.0f));
    return mix(under, metal, cover);
}

struct Seat {
    float x, y, r;
};
constexpr Seat kSeats[] = {{100, 96, 38},  {228, 96, 38},  {330, 50, 16},  {330, 128, 16}, {380, 228, 21},
                           {160, 228, 21}, {236, 228, 21}, {308, 228, 21}, {448, 228, 23}, {70, 228, 7}};
struct Well {
    float x, y, hw, hh, r, depth;  // くぼみ(中心と半幅)
};
constexpr Well kWells[] = {  {408, 70, 7, 46, 3, 0.8f},  {408, 135, 7, 12, 3, 0.8f},
                           {616, 70, 7, 46, 3, 0.8f},   {572, 228, 54, 26, 4, 1.0f},
                           {494, 230, 15, 13, 3, 0.8f}};

// ネジで止める両端は磨いた板。ざらつきはなく、縦に映り込みが走る
Rgb ear(const Rgb& face, float x, float y, float u) {
    if (x >= 36 && x <= 674) return face;
    const float in = x < 36 ? x : x - 674;  // 端の板の左からの位置(0〜36)
    const Rgb base = y < 170 ? Rgb{0.050f, 0.052f, 0.060f} : Rgb{0.085f, 0.135f, 0.180f};
    const float tall = std::fmod(y, 170.0f) / 170.0f;
    Rgb c = base * (1.25f - 0.55f * tall);
    c = c + Rgb{0.80f, 0.86f, 0.95f} * (0.20f * std::exp(-std::pow((in - 11.0f) / 4.5f, 2.0f)) + 0.07f * std::exp(-std::pow((in - 27.0f) / 2.0f, 2.0f)));
    c = c + Rgb{1, 1, 1} * (0.06f * std::exp(-std::pow((tall - 0.30f - in * 0.004f) / 0.10f, 2.0f)));  // 斜めに映る窓
    const float seam = x < 36 ? 36 - x : x - 674;  // 面との境目: 溝と面取りの光
    c = c * (1.0f - 0.7f * std::exp(-std::pow(seam * u / 1.1f, 2.0f)));
    c = c + Rgb{1, 1, 1} * (0.28f * std::exp(-std::pow((seam - 1.8f) / 0.7f, 2.0f)));
    if (std::abs(y - 170.0f) < 1.2f) c = c * 0.25f;  // 上下の板の切れ目
    return c;
}

// 計器の枠を止める小さなネジ
void stud(Rgb& c, float dx, float dy, float slant, float u) {
    const float d = std::hypot(dx, dy);
    if (d > 4) return;
    c = c * (1.0f - 0.6f * std::exp(-std::pow((std::hypot(dx - 0.5f, dy - 0.8f) - 2.5f) / 0.8f, 2.0f)));
    const float head = std::clamp((2.4f - d) * u + 0.5f, 0.0f, 1.0f);
    if (head <= 0) return;
    Rgb metal = Rgb{0.55f, 0.56f, 0.60f} * (1.0f + 0.5f * (-dx * 0.55f - dy * 0.75f) / 2.4f);
    metal = metal * (std::abs(dx * std::sin(slant) - dy * std::cos(slant)) < 0.55f ? 0.25f : 1.0f);
    c = mix(c, metal, head);
}

// 針のメーターの黒い枠と、下の段の計器をまとめる金属の板
Rgb bezels(Rgb c, float x, float y, float px, float py, float u) {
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

void screw(Rgb& c, float x, float y, float u) {
    for (float sx : {18.0f, 692.0f})
        for (float sy : {24.0f, 146.0f, 192.0f, 268.0f}) {
            const float dx = x - sx, dy = y - sy;
            if (std::abs(dx) > 13 || std::abs(dy) > 11) continue;
            const float slot = box(dx, dy, 8, 4.6f, 4.6f);  // ラックの長穴
            c = mix(c, Rgb{0.01f, 0.01f, 0.012f}, 0.5f - slot * u);
            c = c + Rgb{1, 1, 1} * (0.16f * std::exp(-std::pow((slot - 0.8f) / 0.7f, 2.0f)) * smooth(-2, 5, dy));
            const float d = std::hypot(dx, dy);
            c = c * (1.0f - 0.5f * std::exp(-std::pow((std::hypot(dx - 0.8f, dy - 1.2f) - 5.2f) / 1.3f, 2.0f)));
            const float head = std::clamp((5.4f - d) * u + 0.5f, 0.0f, 1.0f);
            if (head <= 0) continue;
            const float lit = (-dx * 0.55f - dy * 0.75f) / 5.4f;
            Rgb metal = Rgb{0.46f, 0.47f, 0.50f} * (0.9f + 0.55f * lit + 0.25f * std::cos(std::atan2(dy, dx) * 2 + 0.8f));
            const float a = (sx < 300 ? 0.5f : -0.7f) + (sy > 170 ? 0.9f : 0.0f);
            const float cx = dx * std::cos(a) + dy * std::sin(a), cy = -dx * std::sin(a) + dy * std::cos(a);
            const float cut = (std::min)(box(cx, cy, 3.4f, 0.85f, 0.4f), box(cx, cy, 0.85f, 3.4f, 0.4f));  // 十字の溝
            metal = mix(metal, Rgb{0.07f, 0.07f, 0.08f}, 0.5f - cut * u);
            c = mix(c, metal, head);
        }
}

}  // namespace

Picture paintFace(int width, int height, float u, float left, float top) {
    Picture out{width, height, std::vector<unsigned>(static_cast<std::size_t>(width) * height)};
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            const float px = i + 0.5f, py = j + 0.5f;
            const float x = (px - left) / u, y = (py - top) / u;
            Rgb c = plate(x, y, px, py);
            c = scrape(c, x, y, px, py, u);
            c = ear(c, x, y, u);
            c = bezels(c, x, y, px, py, u);
            for (const Seat& s : kSeats) {  // つまみの座: 彫った溝と、右下へ落ちる影
                const float dx = x - s.x, dy = y - s.y, d = std::hypot(dx, dy);
                if (d > s.r * 2.2f) continue;
                const float shadow = std::hypot(dx - s.r * 0.16f, dy - s.r * 0.30f);
                c = c * (1.0f - 0.62f * (1.0f - smooth(s.r * 0.82f, s.r * 1.42f, shadow)));
                const float ring = d - s.r - 2.2f;
                c = mix(c, Rgb{0.012f, 0.012f, 0.014f}, 0.5f + (1.3f - std::abs(ring)) * u);
                c = c + Rgb{1, 1, 1} * (0.17f * std::exp(-std::pow((ring - 2.0f) / 0.7f, 2.0f)) * smooth(-s.r, s.r, dx + dy));
            }
            for (const Well& w : kWells) {
                const float dx = x - w.x, dy = y - w.y;
                const float d = box(dx, dy, w.hw, w.hh, w.r);
                if (d > 5) continue;
                if (d > 0) {  // 下の縁に当たる光
                    c = c + Rgb{1, 1, 1} * (0.22f * w.depth * std::exp(-std::pow((d - 1.0f) / 0.8f, 2.0f)) * smooth(-w.hh, w.hh, dy));
                    c = c * (1.0f - 0.4f * std::exp(-d / 1.6f) * smooth(w.hh, -w.hh, dy));
                }
                const float cover = std::clamp(0.5f - d * u, 0.0f, 1.0f);
                if (cover <= 0) continue;
                Rgb floor{0.018f, 0.018f, 0.022f};
                floor = floor + Rgb{1, 1, 1} * (0.07f * smooth(-2.5f, 0.0f, d) * smooth(-w.hh, w.hh, dy));
                c = mix(c, floor, cover);
            }
            // 針のメーターの面: 紙の色に、下の電球のあたたかい光と、枠の内側の影
            const float mx = x - 512, my = y - 60, face = box(mx, my, 78, 38, 5);
            if (face < 1) {
                Rgb paper = Rgb{0.91f, 0.87f, 0.74f} * (1.0f + 0.03f * (noise(px * 0.8f, py * 0.8f) - 0.5f));
                paper = mix(paper, Rgb{1.0f, 0.80f, 0.46f}, 0.62f * std::exp(-(mx * mx / 5200.0f + (my - 42) * (my - 42) / 900.0f)));
                paper = paper * (1.0f - 0.16f * std::hypot(mx / 78, my / 38) * std::hypot(mx / 78, my / 38));
                paper = paper * (1.0f - 0.42f * std::exp(-(my + 38) / 5.0f) - 0.2f * std::exp(-(mx + 78) / 4.0f));
                c = mix(c, paper, 0.5f - face * u);
            }
            screw(c, x, y, u);
            // 面全体を左上の窓の光でそろえ、ざらつきで段差(帯状の縞)を消す
            c = c * std::clamp(1.17f - 0.30f * std::hypot((px / width - 0.18f) * 0.8f, py / height + 0.1f), 0.84f, 1.14f);
            c = c + Rgb{1, 1, 1} * ((hash(i, j) - 0.5f) * 0.012f);
            out.pixels[static_cast<std::size_t>(j) * width + i] = pack(c, 1.0f);
        }
    }
    return out;
}

// 宝石型のランプ: ネジ山の付いた金属の枠に、切子の赤いガラス。点くと中の電球が透ける
Picture paintLamp(float radius, bool lit) {
    const int size = static_cast<int>(std::ceil(radius * 5)) | 1;
    Picture out{size, size, std::vector<unsigned>(static_cast<std::size_t>(size) * size)};
    const float centre = size / 2.0f;
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            Rgb sum{0, 0, 0};
            float covered = 0;
            for (int s = 0; s < 9; ++s) {
                const float x = (i + (s % 3 + 0.5f) / 3 - centre) / radius, y = (j + (s / 3 + 0.5f) / 3 - centre) / radius;
                const float d = std::hypot(x, y), angle = std::atan2(y, x);
                const float facing = d > 0 ? (-0.55f * x - 0.75f * y) / d : 0.0f;
                Rgb c{0, 0, 0};
                float alpha = 0;
                const float shade = std::hypot(x - 0.18f, y - 0.32f);  // 右下へ落ちる影
                alpha = 0.6f * (1.0f - smooth(1.25f, 1.75f, shade));
                if (lit) {
                    const float glow = 0.55f * std::exp(-std::pow((d - 1.2f) / 0.75f, 2.0f));
                    c = Rgb{1.0f, 0.22f, 0.12f};
                    alpha = alpha * (1 - glow) + glow;
                }
                if (d <= 1.45f) {  // 枠
                    const float turn = std::cos(2 * angle + 0.9f);
                    c = Rgb{0.50f, 0.51f, 0.55f} * (0.85f + 0.35f * turn + 0.45f * facing * smooth(1.25f, 1.45f, d));
                    c = c * (1.0f - 0.55f * std::exp(-std::pow((d - 1.22f) / 0.05f, 2.0f)));
                    c = c * (1.0f - 0.75f * (1.0f - smooth(1.0f, 1.14f, d)));  // ガラスの周りの溝
                    if (lit) c = c + Rgb{0.55f, 0.08f, 0.04f} * std::exp(-(d - 1.0f) / 0.14f);
                    alpha = 1;
                }
                if (d <= 1.0f) {  // ガラス
                    const float sector = std::floor((angle + 3.14159265f) / 0.5235988f);
                    const float facet = d > 0.55f ? (std::fmod(sector, 2.0f) < 0.5f ? 1.22f : 0.82f) : 1.0f;
                    const float dome = std::sqrt((std::max)(0.0f, 1.0f - d * d * 0.85f));
                    if (lit) {
                        c = Rgb{1.0f, 0.16f, 0.08f} * (0.75f + 0.25f * dome) * facet;
                        c = mix(c, Rgb{1.0f, 0.86f, 0.62f}, 0.9f * std::exp(-d * d / 0.14f));
                    } else {
                        c = Rgb{0.30f, 0.035f, 0.035f} * (0.45f + 0.75f * dome) * facet;
                        c = c + Rgb{0.22f, 0.03f, 0.02f} * std::exp(-((x - 0.22f) * (x - 0.22f) + (y - 0.38f) * (y - 0.38f)) / 0.12f);
                    }
                    const float spot = std::hypot(x + 0.34f, (y + 0.42f) * 1.35f);
                    c = c + Rgb{1, 1, 1} * (0.85f * (1.0f - smooth(0.08f, 0.30f, spot)));
                    alpha = 1;
                }
                sum = sum + c * alpha;
                covered += alpha;
            }
            if (covered <= 0) continue;
            out.pixels[static_cast<std::size_t>(j) * size + i] = pack(sum * (1.0f / covered), covered / 9.0f);
        }
    }
    return out;
}

Picture paintKnob(float radius, double value, Cap cap, bool dim) {
    const int size = static_cast<int>(std::ceil(radius * 2)) + 4;
    Picture out{size, size, std::vector<unsigned>(static_cast<std::size_t>(size) * size)};
    const float centre = size / 2.0f, turn = static_cast<float>((-135.0 + 270.0 * value) * 3.14159265358979 / 180.0);
    const float wx = std::sin(turn), wy = -std::cos(turn);  // 指し位置の向き
    const float sunX = -0.55f, sunY = -0.70f;
    const bool big = cap == Cap::Big;
    const float ribs = big ? 36.0f : cap == Cap::Small ? 24.0f : 28.0f;
    const auto shade = [&](float x, float y) {
        const float d = std::hypot(x, y), nx = d > 0 ? x / d : 0, ny = d > 0 ? y / d : 0;
        const float angle = std::atan2(y, x), facing = nx * sunX + ny * sunY;
        // 胴: 縦の刻みが入った黒い樹脂。外へ向かって下る
        const float rib = std::clamp(std::cos((angle - turn) * ribs) * 1.8f, -1.0f, 1.0f);
        const float side = std::sin((angle - turn) * ribs) * (nx * sunY - ny * sunX);
        Rgb c = Rgb{0.075f, 0.075f, 0.085f} * (1.0f + 0.35f * rib);
        c = c + Rgb{1, 1, 1} * ((std::max)(facing, 0.0f) * 0.20f * smooth(0.68f, 1.0f, d) + side * 0.07f * smooth(0.74f, 0.84f, d));
        c = c + Rgb{1, 1, 1} * (0.30f * std::exp(-std::pow((d - 0.965f) / 0.022f, 2.0f)) * std::pow((std::max)(facing, 0.0f), 2.0f));
        c = c + Rgb{1, 1, 1} * (0.10f * std::exp(-std::pow((d - 0.965f) / 0.025f, 2.0f)) * (std::max)(-facing, 0.0f));
        // 天面: 面取りした金属。回し磨きの筋は円すい形に光る
        const float top = big ? 0.64f : 0.68f;
        const Rgb metal = cap == Cap::Lower ? Rgb{0.80f, 0.72f, 0.56f} : Rgb{0.74f, 0.75f, 0.78f};
        c = c * (1.0f - 0.55f * std::exp(-std::pow((std::hypot(x - 0.05f, y - 0.09f) - top - 0.03f) / 0.06f, 2.0f)));
        if (d < top + 0.03f) {
            const float cone = std::cos(2 * (angle - std::atan2(sunY, sunX)));
            const float groove = noise(d * radius * 0.9f, 3.0f) - 0.5f;
            Rgb face = metal * (0.80f + 0.20f * cone + 0.10f * std::cos(4 * angle + 1.1f) + 0.16f * groove - 0.10f * y);
            const float chamfer = smooth(top - 0.07f, top, d);
            face = mix(face, metal * (0.72f + 0.55f * facing), chamfer);
            face = face + Rgb{1, 1, 1} * (0.45f * chamfer * std::pow((std::max)(facing, 0.0f), 6.0f));
            c = mix(c, face, (top - d) * radius + 0.5f);
        }
        // 指し位置の線: 胴と天面を通して彫って白を流す
        const float along = std::clamp(x * wx + y * wy, top - 0.42f, 0.95f);
        const float mark = std::hypot(x - wx * along, y - wy * along);
        const float width = big ? 0.045f : 0.075f;
        c = mix(c, d < top ? Rgb{0.08f, 0.08f, 0.09f} : Rgb{0.97f, 0.97f, 0.94f}, (width - mark) * radius + 0.5f);
        return c;
    };
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            Rgb sum{0, 0, 0};
            float covered = 0;
            for (int s = 0; s < 9; ++s) {
                const float x = (i + (s % 3 + 0.5f) / 3 - centre) / radius, y = (j + (s / 3 + 0.5f) / 3 - centre) / radius;
                const float rim = 1.0f + 0.018f * std::clamp(std::cos((std::atan2(y, x) - turn) * ribs) * 2.0f, -1.0f, 1.0f) - 0.018f;
                if (std::hypot(x, y) > rim) continue;
                sum = sum + shade(x, y);
                covered += 1;
            }
            if (covered <= 0) continue;
            Rgb c = sum * (1.0f / covered);
            if (dim) c = mix(c, Rgb{0.12f, 0.17f, 0.21f}, 0.62f);
            out.pixels[static_cast<std::size_t>(j) * size + i] = pack(c, covered / 9.0f);
        }
    }
    return out;
}

}  // namespace dropa::fx::comp76
