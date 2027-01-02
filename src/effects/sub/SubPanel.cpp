// Dropa Sub の画面。つや消しの黒い板に、横に引くつまみ、赤いランプ、押しボタン
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "Logo.h"
#include "SubPanel.h"
#include "SubParams.h"

namespace dropa::fx::sub {
namespace {

const Color kPlate{0x16171a}, kPlateTop{0x1e1f23}, kSlot{0x050506}, kText{0xe6e8eb}, kDim{0x9a9ea6}, kMark{0x4b4e55};
const Color kRed{0xff4a4a}, kDark{0x3a1d1f}, kKnob{0x2b2d32}, kKnobTop{0x474a52}, kAmber{0xffb454}, kWhite{0xffffff};

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
D2D1_RECT_F box(float x, float y, float w, float h) { return D2D1::RectF(x, y, x + w, y + h); }

// 横長の機材を中央で切って上下に積んだ形。480x390 を基準に、窓の大きさに合わせて縮め広げして中央に置く
struct Layout {
    float u, left, top;
    D2D1_RECT_F sliders[2], bypass, lamps, over;
    Layout(float w, float h) {
        u = (std::min)(w / 480.0f, h / 390.0f);
        left = (w - 480 * u) / 2;
        top = (h - 390 * u) / 2;
        sliders[0] = at(210, 62, 240, 50);
        bypass = at(374, 192, 76, 50);
        lamps = at(30, 147, 310, 96);
        sliders[1] = at(30, 322, 240, 50);
        over = at(30, 90, 70, 24);
    }
    D2D1_RECT_F at(float x, float y, float w, float h) const { return box(left + x * u, top + y * u, w * u, h * u); }
    // つまみの中心が動く端から端
    float knobLeft(int i) const { return sliders[i].left + 16 * u; }
    float knobRight(int i) const { return sliders[i].right - 16 * u; }
};

class SubPanel : public Panel {
public:
    explicit SubPanel(Effect& effect) : effect_(effect) {}
    ~SubPanel() override { release(); }

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        const float u = at.u;
        c.clear(kPlate);
        c.gradient(D2D1::RectF(0, 0, w, h * 0.55f), kPlateTop, kPlate);
        for (float seam : {130.0f, 260.0f}) {
            const float y = at.top + seam * u;
            c.line(0, y, w, y, Color{0x000000, 0.7f}, 2 * u);
            c.line(0, y + 2 * u, w, y + 2 * u, Color{kWhite.rgb, 0.05f}, 1 * u);
        }
        drawLogo(c, at.left + 30 * u, at.top + 46 * u, 1.3f * u);
        const auto name = [&](float y, const wchar_t* value) {
            c.text(value, at.at(290, y, 160, 18), 13 * u, kDim, Align::Right);
        };
        name(322, L"SUBHARMONIC");
        name(340, L"SYNTHESIZER");
        drawLamps(c, at);
        drawOver(c, at);
        drawSlider(c, at, 0, kLevel, L"SUB LEVEL");
        drawSlider(c, at, 1, kBoost, L"LOW BOOST");
        drawBypass(c, at);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (inside(at.bypass, x, y)) {
            set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
            return;
        }
        const int i = sliderAt(at, x, y);
        if (i < 0) return;
        held_ = i;
        effect_.beginEdit(i == 0 ? kLevel : kBoost);
        lastX_ = x;
        move(at, x, false);
    }
    void drag(float x, float, float w, float h, bool fine) override {
        if (held_ < 0) return;
        move(Layout(w, h), x, fine);
    }
    void release() override {
        if (held_ >= 0) effect_.endEdit(held_ == 0 ? kLevel : kBoost);
        held_ = -1;
    }
    void doubleClick(float x, float y, float w, float h) override {
        const int i = sliderAt(Layout(w, h), x, y);
        if (i >= 0) set(i == 0 ? kLevel : kBoost, params()[i == 0 ? kLevel : kBoost].initial);
    }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const int i = sliderAt(Layout(w, h), x, y);
        if (i < 0) return;
        const int id = i == 0 ? kLevel : kBoost;
        set(id, std::clamp(effect_.value(id) + steps * (fine ? 0.005 : 0.05), 0.0, 1.0));
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (inside(at.bypass, x, y)) return IDC_HAND;
        return sliderAt(at, x, y) >= 0 ? IDC_SIZEWE : IDC_ARROW;
    }

private:
    static int sliderAt(const Layout& at, float x, float y) {
        for (int i = 0; i < 2; ++i)
            if (inside(at.sliders[i], x, y)) return i;
        return -1;
    }
    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }
    // 押した所へ寄せる。細かく動かす時は、動いた分の 1/8 だけ
    void move(const Layout& at, float x, bool fine) {
        const int id = held_ == 0 ? kLevel : kBoost;
        const double span = at.knobRight(held_) - at.knobLeft(held_);
        const double value = fine ? effect_.value(id) + (x - lastX_) / span / 8 : (x - at.knobLeft(held_)) / span;
        lastX_ = x;
        effect_.performEdit(id, std::clamp(value, 0.0, 1.0));
    }

    void drawLamps(Canvas& c, const Layout& at) {
        const float u = at.u;
        c.fill(at.lamps, kSlot, 8 * u);
        static const wchar_t* names[kLamps] = {L"28", L"34", L"40", L"50"};
        const bool bypass = effect_.value(kBypass) >= 0.5;
        const float wide = (at.lamps.right - at.lamps.left - 24 * u) / kLamps;
        for (int l = 0; l < kLamps; ++l) {
            const float peak = effect_.history().takeMeter(l);
            const float now = peak > 0.0f && !bypass ? std::clamp(1.0f + 20.0f * std::log10(peak) / 40.0f, 0.15f, 1.0f) : 0.0f;
            glow_[l] = (std::max)(now, glow_[l] * 0.86f);
            const float x = at.lamps.left + 12 * u + wide * (l + 0.5f), y = at.lamps.top + 36 * u, g = glow_[l];
            if (g > 0.02f) c.circle(x, y, 17 * u, Color{kRed.rgb, 0.16f * g});
            c.circle(x, y, 9 * u, kDark);
            if (g > 0.02f) c.circle(x, y, 9 * u, Color{kRed.rgb, g});
            c.text(names[l], D2D1::RectF(x - 30 * u, at.lamps.bottom - 38 * u, x + 30 * u, at.lamps.bottom - 16 * u), 16 * u,
                   g > 0.3f ? kText : kDim);
        }
        c.text(L"Hz", D2D1::RectF(at.lamps.right - 40 * u, at.lamps.bottom - 18 * u, at.lamps.right - 8 * u, at.lamps.bottom - 2 * u),
               11 * u, kDim, Align::Right);
    }

    // 出力が 0dB をちょっとでも超えたら 3 秒点く
    void drawOver(Canvas& c, const Layout& at) {
        const float u = at.u;
        const unsigned overs = effect_.history().overs();
        const ULONGLONG now = GetTickCount64();
        if (overs != overs_) {
            overs_ = overs;
            until_ = now + 3000;
        }
        const bool lit = now < until_;
        const float x = at.over.left + 6 * u, y = (at.over.top + at.over.bottom) / 2;
        if (lit) c.circle(x, y, 10 * u, Color{kRed.rgb, 0.2f});
        c.circle(x, y, 5 * u, lit ? kRed : kDark);
        c.text(L"OVER", D2D1::RectF(x + 12 * u, at.over.top, at.over.right, at.over.bottom), 11 * u, lit ? kText : kDim, Align::Left);
    }

    void drawSlider(Canvas& c, const Layout& at, int i, int id, const wchar_t* name) {
        const float u = at.u;
        const D2D1_RECT_F& r = at.sliders[i];
        const float from = at.knobLeft(i), to = at.knobRight(i), middle = (r.top + r.bottom) / 2;
        c.text(name, D2D1::RectF(r.left, r.top - 26 * u, r.right, r.top - 6 * u), 13 * u, kText, Align::Left, true);
        wchar_t value[16];
        const double v = effect_.value(id);
        if (id == kBoost)
            std::swprintf(value, 16, L"+%.1f dB", boostDb(v));
        else
            std::swprintf(value, 16, L"%.1f", levelPlain(v));
        c.text(value, D2D1::RectF(r.left, r.top - 26 * u, r.right, r.top - 6 * u), 13 * u, kDim, Align::Right);
        for (int m = 0; m <= 10; ++m) {
            const float x = from + (to - from) * m / 10;
            const float tall = (m % 5 == 0 ? 21.0f : 16.0f) * u;
            c.line(x, middle - tall, x, middle - 9 * u, kMark, 1.4f * u);
            c.line(x, middle + 9 * u, x, middle + tall, kMark, 1.4f * u);
        }
        c.fill(D2D1::RectF(r.left, middle - 4 * u, r.right, middle + 4 * u), kSlot, 4 * u);
        const float x = from + (to - from) * static_cast<float>(v);
        const D2D1_RECT_F knob = D2D1::RectF(x - 16 * u, middle - 22 * u, x + 16 * u, middle + 24 * u);
        c.fill(D2D1::RectF(knob.left, knob.top + 4 * u, knob.right, knob.bottom + 5 * u), Color{0x000000, 0.5f}, 5 * u);
        c.gradient(knob, kKnobTop, kKnob, 5 * u);
        c.line(x, knob.top + 7 * u, x, knob.bottom - 7 * u, kText, 2.4f * u);
    }

    void drawBypass(Canvas& c, const Layout& at) {
        const float u = at.u;
        const D2D1_RECT_F& r = at.bypass;
        const bool on = effect_.value(kBypass) >= 0.5;
        const float sunk = on ? 3 * u : 0.0f;  // 押し込まれた形
        c.fill(D2D1::RectF(r.left - 4 * u, r.top + 2 * u, r.right + 4 * u, r.bottom + 2 * u), kSlot, 8 * u);
        const D2D1_RECT_F cap = D2D1::RectF(r.left, r.top + 5 * u + sunk, r.right, r.bottom - 5 * u + sunk * 0.4f);
        if (on)
            c.fill(cap, kAmber, 5 * u);
        else
            c.gradient(cap, kKnobTop, kKnob, 5 * u);
        c.text(L"BYPASS", D2D1::RectF(r.left - 8 * u, r.top - 26 * u, r.right + 8 * u, r.top - 6 * u), 13 * u, on ? kAmber : kText,
               Align::Center, true);
    }

    Effect& effect_;
    float glow_[kLamps] = {};
    unsigned overs_ = 0;
    ULONGLONG until_ = 0;
    int held_ = -1;
    float lastX_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<SubPanel>(effect); }

}  // namespace dropa::fx::sub
