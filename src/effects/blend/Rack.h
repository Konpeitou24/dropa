#pragma once
// 下の段の画面: 色付けのつまみ、MIX、TRUE OUT、AUTO、左右の出力の明かり、OVER。
// 座標は 710x290 の面の上で、この段は y が 170 から 290
#include <array>

#include "../common/Knobs.h"
#include "../common/PushKey.h"

namespace dropa::fx::blend {

struct Ids {
    int mix, transformer, saturation, pressure, trueOut, automatic;
};
// 面の原点の置き場所(画素)と、1 単位の画素数
struct Place {
    float left, top, u;
    D2D1_RECT_F at(float x, float y, float w, float h) const {
        return D2D1::RectF(left + x * u, top + y * u, left + (x + w) * u, top + (y + h) * u);
    }
};

class Rack {
public:
    Rack(Effect& effect, const Ids& ids) : effect_(effect), ids_(ids), knobs_(effect) {}

    std::array<hw::Knob, 5> knobs(const Place& at) const;
    D2D1_RECT_F automatic(const Place& at) const { return at.at(481, 217, 26, 22); }

    void draw(Canvas& c, const Place& at);
    bool press(const Place& at, float x, float y);  // 受けたら true
    void drag(const Place& at, float y, bool fine) { knobs_.drag(y, at.u, fine); }
    void release();
    void doubleClick(const Place& at, float x, float y);
    void wheel(const Place& at, float x, float y, float steps, bool fine);
    LPCWSTR cursor(const Place& at, float x, float y) const;  // 何も無ければ null

private:
    // 色付けの3つは、MIX が 0 の間は触れない
    bool usable(int id) const {
        const bool colour = id == ids_.transformer || id == ids_.saturation || id == ids_.pressure;
        return !colour || effect_.value(ids_.mix) > 0.0;
    }
    bool find(const Place& at, float x, float y, hw::Knob& found) const;
    void drawLevels(Canvas& c, const Place& at);
    void drawOver(Canvas& c, const Place& at);

    Effect& effect_;
    Ids ids_;
    hw::Knobs knobs_;
    hw::PushKey autoKey_;
    bool autoPushed_ = false;
    float shown_[2] = {-100.0f, -100.0f}, held_db_ = -100.0f;
    ULONGLONG holdUntil_ = 0, until_ = 0;
    unsigned overs_ = 0;
    hw::Picture lamp_;
    float lampRadius_ = 0;
    bool lampLit_ = false;
};

}  // namespace dropa::fx::blend
