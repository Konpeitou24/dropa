#pragma once
// 実機の RATIO と METER の押しボタン。指で押している間は底まで沈み、離すと少し跳ねて段に収まる
#include <windows.h>

#include <algorithm>

#include "../common/Canvas.h"

namespace dropa::fx::comp76 {

class PushKey {
public:
    // 深さは 0 が出た位置、1 が掛かって止まる位置
    void draw(Canvas& c, const D2D1_RECT_F& r, bool latched, bool pushed, float u) {
        move(pushed ? 1.5f : latched ? 1.0f : 0.0f);
        const float d = std::clamp(depth_, -0.15f, 1.6f), in = std::clamp(d, 0.0f, 1.0f);
        const float sunk = 2.2f * d * u, thin = 0.8f * std::max(d, 0.0f) * u;
        c.fill(D2D1::RectF(r.left - u, r.top - u, r.right + u, r.bottom + 2 * u), Color{0x050506}, 2 * u);
        const D2D1_RECT_F cap = D2D1::RectF(r.left + u + thin, r.top + sunk, r.right - u - thin, r.bottom - 3 * u + sunk);
        c.gradient(cap, mix(0x4a4d53, 0x0c0d0f, in), mix(0x1a1b1f, 0x1c1d21, in), u);
        c.fill(D2D1::RectF(cap.left, cap.bottom - 2 * u, cap.right, cap.bottom), Color{0x000000, 0.25f});
        c.stroke(cap, Color{0xffffff, 0.22f - 0.12f * in}, u, u);
        c.line(cap.left + 2 * u, cap.top + u, cap.right - 2 * u, cap.top + u, Color{0xffffff, 0.45f * (1 - in)}, u);
    }

private:
    static Color mix(unsigned a, unsigned b, float t) {
        unsigned out = 0;
        for (int shift : {0, 8, 16}) {
            const float from = static_cast<float>(a >> shift & 255), to = static_cast<float>(b >> shift & 255);
            out |= static_cast<unsigned>(from + (to - from) * t) << shift;
        }
        return Color{out};
    }
    // ばねの動き。最初の1回は動かさずに置く
    void move(float target) {
        LARGE_INTEGER count, rate;
        QueryPerformanceCounter(&count);
        QueryPerformanceFrequency(&rate);
        float dt = last_ ? static_cast<float>(count.QuadPart - last_) / rate.QuadPart : 0.0f;
        if (!last_) depth_ = target;
        last_ = count.QuadPart;
        for (dt = (std::min)(dt, 0.05f); dt > 0; dt -= 0.004f) {
            const float h = (std::min)(dt, 0.004f);
            speed_ += ((target - depth_) * 1100.0f - speed_ * 34.0f) * h;
            depth_ += speed_ * h;
        }
    }

    float depth_ = 0.0f, speed_ = 0.0f;
    long long last_ = 0;
};

}  // namespace dropa::fx::comp76
