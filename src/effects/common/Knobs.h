#pragma once
// 画面のつまみ。上へ引くと右へ回り、2回押すと戻る。絵は回した時と大きさが変わった時だけ塗り直す
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "Canvas.h"
#include "Effect.h"
#include "Hardware.h"
#include "Lettering.h"

namespace dropa::fx::hw {

struct Knob {
    float x, y, radius;
    int id;
    Cap cap;
};

inline const Color kText{0xe6e8eb}, kDim{0x8f939b}, kMark{0x52555d}, kAmber{0xffb454};

inline D2D1_POINT_2F polar(float x, float y, float r, float degrees) {
    const float a = degrees * 3.14159265f / 180;
    return D2D1::Point2F(x + r * std::cos(a), y + r * std::sin(a));
}
inline bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
inline bool on(const Knob& k, float x, float y) { return std::hypot(x - k.x, y - k.y) <= k.radius * 1.35f; }

class Knobs {
public:
    explicit Knobs(Effect& effect) : effect_(effect) {}
    ~Knobs() { release(); }

    // 目盛り、胴、名前。numbers は目盛りに値を書く
    void draw(Canvas& c, const Knob& k, const wchar_t* name, float u, bool usable, bool numbers = false, bool nameAbove = false) {
        const bool big = k.cap == Cap::Big;
        const float ring = k.radius + (big ? 9 : 6) * u;
        const int marks = big ? 13 : 7;
        for (int m = 0; m < marks; ++m) {
            const float a = 135.0f + 270.0f * m / (marks - 1);
            const bool labelled = numbers && (big ? m % 3 == 0 : m == 0 || m == marks - 1);
            const D2D1_POINT_2F from = polar(k.x, k.y, ring - 3 * u, a), to = polar(k.x, k.y, ring + (labelled ? u : 0), a);
            c.line(from.x, from.y, to.x, to.y, labelled ? kDim : kMark, u);
            if (!labelled) continue;
            const double plain = effect_.info().params[k.id].plain(static_cast<double>(m) / (marks - 1));
            wchar_t number[8];
            std::swprintf(number, 8, L"%.0f", std::abs(plain) < 0.5 ? 0.0 : plain);
            const D2D1_POINT_2F p = polar(k.x, k.y, ring + 10 * u, a);
            letter(c, number, p.x, p.y, 7.5f * u, kDim, Align::Center, 0.85f);
        }
        drawCap(c, k, !usable);
        const float gap = k.radius + (big ? 19.0f : 16.0f) * u;
        letter(c, name, k.x, nameAbove ? k.y - gap : k.y + gap, 7 * u, usable ? kText : kDim);
    }

    bool held() const { return held_ >= 0; }
    void press(const Knob& k, float y) {
        held_ = k.id;
        lastY_ = y;
        effect_.beginEdit(held_);
    }
    void drag(float y, float u, bool fine) {
        if (held_ < 0) return;
        const double step = (lastY_ - y) / (u * (fine ? 1600.0 : 200.0));
        lastY_ = y;
        effect_.performEdit(held_, std::clamp(effect_.value(held_) + step, 0.0, 1.0));
    }
    void release() {
        if (held_ >= 0) effect_.endEdit(held_);
        held_ = -1;
    }
    void reset(const Knob& k) { set(k.id, effect_.info().params[k.id].initial); }
    void wheel(const Knob& k, float steps, bool fine) {
        set(k.id, std::clamp(effect_.value(k.id) + steps * (fine ? 0.005 : 0.04), 0.0, 1.0));
    }
    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }

private:
    struct Painted {
        float radius = 0;
        double value = 0;
        bool dim = false;
        Picture picture;
    };
    void drawCap(Canvas& c, const Knob& k, bool dim) {
        Painted& p = caps_[k.id];
        const double value = effect_.value(k.id);
        if (p.radius != k.radius || p.value != value || p.dim != dim) p = {k.radius, value, dim, paintKnob(k.radius, value, k.cap, dim)};
        const float left = k.x - p.picture.width / 2.0f, top = k.y - p.picture.height / 2.0f;
        c.image(p.picture.pixels, p.picture.width, p.picture.height,
                D2D1::RectF(left, top, left + p.picture.width, top + p.picture.height));
    }

    Effect& effect_;
    std::map<int, Painted> caps_;
    int held_ = -1;
    float lastY_ = 0;
};

}  // namespace dropa::fx::hw
