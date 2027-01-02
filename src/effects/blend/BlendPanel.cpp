// Dropa Blend の画面。下の段(Rack)と BYPASS のボタン
#include <windows.h>

#include <cmath>

#include "BlendLayout.h"
#include "BlendPanel.h"
#include "BlendParams.h"

namespace dropa::fx::blend {
namespace {

// BYPASS は横の字も押せる
bool onBypass(const BlendLayout& at, float x, float y) {
    const D2D1_RECT_F& r = at.bypass;
    return x >= r.left && x <= r.right + 40 * at.place.u && y >= r.top && y <= r.bottom;
}

class BlendPanel : public Panel {
public:
    explicit BlendPanel(Effect& effect) : effect_(effect), rack_(effect, {kMix, kTransformer, kSaturation, kPressure, kTrueOut, kAuto}) {}

    void draw(Canvas& c, float w, float h) override {
        const BlendLayout at(w, h);
        const float u = at.place.u;
        const int width = static_cast<int>(std::lround(w)), height = static_cast<int>(std::lround(h));
        if (face_.width != width || face_.height != height)
            face_ = hw::paint(width, height, u, at.place.left, at.place.top,
                              [u](float x, float y, float px, float py) { return shadeRack(x, y, px, py, u, true); });
        c.image(face_.pixels, face_.width, face_.height, D2D1::RectF(0, 0, w, h));
        const bool off = effect_.value(kBypass) >= 0.5;
        key_.draw(c, at.bypass, off, pushed_, u);
        hw::letter(c, L"BYPASS", at.bypass.right + 4 * u, (at.bypass.top + at.bypass.bottom) / 2, 7.0f * u,
                   off ? hw::kAmber : hw::kText, Align::Left);
        rack_.draw(c, at.place);
    }
    void press(float x, float y, float w, float h) override {
        const BlendLayout at(w, h);
        if (!onBypass(at, x, y)) {
            rack_.press(at.place, x, y);
            return;
        }
        pushed_ = true;
        const double next = effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0;
        effect_.beginEdit(kBypass);
        effect_.performEdit(kBypass, next);
        effect_.endEdit(kBypass);
    }
    void drag(float, float y, float w, float h, bool fine) override { rack_.drag(BlendLayout(w, h).place, y, fine); }
    void release() override {
        pushed_ = false;
        rack_.release();
    }
    void doubleClick(float x, float y, float w, float h) override { rack_.doubleClick(BlendLayout(w, h).place, x, y); }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        rack_.wheel(BlendLayout(w, h).place, x, y, steps, fine);
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const BlendLayout at(w, h);
        if (onBypass(at, x, y)) return IDC_HAND;
        const LPCWSTR below = rack_.cursor(at.place, x, y);
        return below ? below : IDC_ARROW;
    }

private:
    Effect& effect_;
    Rack rack_;
    hw::PushKey key_;
    bool pushed_ = false;
    hw::Picture face_;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<BlendPanel>(effect); }

}  // namespace dropa::fx::blend
