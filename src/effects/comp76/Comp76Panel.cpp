// Dropa 76 Comp の画面。上は黒い板のコンプ、下は別の色のミキサー(blend の段)
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

#include "../blend/Rack.h"
#include "Comp76Art.h"
#include "Comp76Layout.h"
#include "Comp76Panel.h"
#include "Logo.h"

namespace dropa::fx::comp76 {
namespace {

using hw::inside;
using hw::kAmber;
using hw::kText;

const Color kPlate{0x141518}, kPlateTop{0x1f2024};
const Color kInk{0x2a2724}, kHot{0xc23b32};

// 針の振れ(0〜1)。GR は 0 が右で、下げるほど左。出力は VU(0VU は +4 で -18dBFS、+8 で -14dBFS)
float reduction(float db) {
    const float left = std::pow(10.0f, -(std::min)(db, 30.0f) / 20.0f);
    return (left - 0.0316f) / (1.0f - 0.0316f) * 0.76f;
}
float volume(float vu) { return std::clamp(std::pow(10.0f, vu / 20.0f) / std::pow(10.0f, 3.0f / 20.0f), 0.0f, 1.08f); }

class Comp76Panel : public Panel {
public:
    explicit Comp76Panel(Effect& effect)
        : effect_(effect), knobs_(effect), rack_(effect, {kMix, kTransformer, kSaturation, kPressure, kTrueOut, kAuto}) {}

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        const float u = at.u;
        c.clear(kPlate);
        c.gradient(D2D1::RectF(0, 0, w, h * 0.6f), kPlateTop, kPlate);
        drawFace(c, at, w, h);
        static const wchar_t* names[4] = {L"INPUT", L"OUTPUT", L"ATTACK", L"RELEASE"};
        // 実機と同じで、ATTACK の名前だけ上
        for (int i = 0; i < 4; ++i) knobs_.draw(c, at.knobs[i], names[i], u, true, true, i == kAttackKnob);
        drawMeter(c, at);
        drawButtons(c, at);
        drawLogo(c, at.left + 452 * u, at.top + 127 * u, 0.72f * u);
        rack_.draw(c, at.place());
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        for (int r = 0; r < kRatios; ++r)
            if (inside(at.ratios[r], x, y)) {
                pushed_ = r;
                return knobs_.set(kRatio, ratioValue(r));
            }
        for (int i = 0; i < kMeters; ++i)
            if (inside(at.meters[i], x, y)) {
                pushed_ = kRatios + i;
                return turn(i);
            }
        if (rack_.press(at.place(), x, y)) return;
        if (const hw::Knob* k = knobAt(at, x, y)) knobs_.press(*k, y);
    }
    void drag(float, float y, float w, float h, bool fine) override {
        const Layout at(w, h);
        knobs_.drag(y, at.u, fine);
        rack_.drag(at.place(), y, fine);
    }
    void release() override {
        pushed_ = -1;
        knobs_.release();
        rack_.release();
    }
    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (const hw::Knob* k = knobAt(at, x, y)) return knobs_.reset(*k);
        rack_.doubleClick(at.place(), x, y);
    }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        for (const D2D1_RECT_F& r : at.meters)
            if (inside(r, x, y)) return turn(std::clamp(meter() + (steps > 0 ? -1 : 1), 0, kMeters - 1));
        if (const hw::Knob* k = knobAt(at, x, y)) return knobs_.wheel(*k, steps, fine);
        rack_.wheel(at.place(), x, y, steps, fine);
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        for (const D2D1_RECT_F& r : at.ratios)
            if (inside(r, x, y)) return IDC_HAND;
        for (const D2D1_RECT_F& r : at.meters)
            if (inside(r, x, y)) return IDC_HAND;
        if (knobAt(at, x, y)) return IDC_SIZENS;
        const LPCWSTR below = rack_.cursor(at.place(), x, y);
        return below ? below : IDC_ARROW;
    }

private:
    static constexpr int kAttackKnob = 2, kMeters = 4;

    // METER のボタンは上から GR、+8、+4、BYPASS(かけない)
    int meter() const { return effect_.value(kBypass) >= 0.5 ? 3 : static_cast<int>(std::lround(effect_.value(kView) * 2)); }
    void turn(int i) {
        if (i == meter()) return;
        if (i < 3) knobs_.set(kView, i / 2.0);
        knobs_.set(kBypass, i == 3 ? 1.0 : 0.0);
    }
    static const hw::Knob* knobAt(const Layout& at, float x, float y) {
        for (const hw::Knob& k : at.knobs)
            if (hw::on(k, x, y)) return &k;
        return nullptr;
    }

    // 面は大きさが変わった時だけ塗り直す
    void drawFace(Canvas& c, const Layout& at, float w, float h) {
        const int width = static_cast<int>(std::lround(w)), height = static_cast<int>(std::lround(h));
        if (face_.width != width || face_.height != height) face_ = paintFace(width, height, at.u, at.left, at.top);
        c.image(face_.pixels, face_.width, face_.height, D2D1::RectF(0, 0, w, h));
    }

    void drawMeter(Canvas& c, const Layout& at) {
        const float u = at.u;
        const D2D1_RECT_F& r = at.meter;
        const int view = static_cast<int>(std::lround(effect_.value(kView) * 2));
        const bool output = view > 0;
        const float down = effect_.history().takeMeter(0), peak = effect_.history().takeMeter(1);
        const float vu = peak > 0 ? 20.0f * std::log10(peak / 1.4142f) + (view == 1 ? 14.0f : 18.0f) : -60.0f;
        const float want = output ? volume(vu) : reduction(down);
        needle_ += (want - needle_) * 0.35f;  // 針の重さ
        const float x = (r.left + r.right) / 2, y = r.bottom + 40 * u, reach = 92 * u;
        const auto angle = [](float t) { return -132.0f + 84.0f * t; };
        c.arc(x, y, reach, angle(0), angle(1), kInk, 1.2f * u);
        const auto mark = [&](float t, const wchar_t* name, bool hot) {
            const D2D1_POINT_2F a = hw::polar(x, y, reach, angle(t)), b = hw::polar(x, y, reach + 6 * u, angle(t));
            c.line(a.x, a.y, b.x, b.y, hot ? kHot : kInk, 1.2f * u);
            const D2D1_POINT_2F p = hw::polar(x, y, reach + 14 * u, angle(t));
            hw::letter(c, name, p.x, p.y, 7.5f * u, hot ? kHot : kInk);
        };
        if (output) {
            static const std::pair<float, const wchar_t*> marks[] = {{-20, L"-20"}, {-10, L"-10"}, {-5, L"-5"}, {-2, L"-2"}, {0, L"0"}, {3, L"+3"}};
            for (const auto& [db, name] : marks) mark(volume(db), name, db > 0);
            c.arc(x, y, reach + 2 * u, angle(volume(0)), angle(1), kHot, 3 * u);
        } else {
            static const std::pair<float, const wchar_t*> marks[] = {{20, L"20"}, {10, L"10"}, {7, L"7"}, {5, L"5"}, {3, L"3"}, {1, L"1"}, {0, L"0"}};
            for (const auto& [db, name] : marks) mark(reduction(db), name, false);
        }
        // 間の細かい目盛り
        const auto tick = [&](float t, bool hot) {
            const D2D1_POINT_2F a = hw::polar(x, y, reach, angle(t)), b = hw::polar(x, y, reach + 3 * u, angle(t));
            c.line(a.x, a.y, b.x, b.y, hot ? kHot : kInk, 0.7f * u);
        };
        if (output)
            for (int db = -9; db <= 3; ++db) tick(volume(static_cast<float>(db)), db > 0);
        else
            for (int db = 1; db <= 19; ++db) tick(reduction(static_cast<float>(db)), false);
        hw::letter(c, output ? L"VU" : L"GR", (r.left + r.right) / 2, r.bottom - 26 * u, 9 * u, kInk);
        const D2D1_POINT_2F from = hw::polar(x, y, 58 * u, angle(needle_)), tip = hw::polar(x, y, reach + 4 * u, angle(needle_));
        c.line(from.x + 2 * u, from.y + 2 * u, tip.x + 2 * u, tip.y + 2 * u, Color{0x000000, 0.18f}, 1.8f * u);  // 針の影
        c.line(from.x, from.y, tip.x, tip.y, kHot, 1.6f * u);
        // 針の根元を隠す覆いと、0 を合わせるネジ
        const float mid = (r.left + r.right) / 2;
        c.fill(D2D1::RectF(mid - 22 * u, r.bottom - 13 * u, mid + 22 * u, r.bottom), Color{0x17181b}, 6 * u);
        c.fill(D2D1::RectF(mid - 22 * u, r.bottom - 5 * u, mid + 22 * u, r.bottom), Color{0x17181b});
        c.line(mid - 17 * u, r.bottom - 12 * u, mid + 17 * u, r.bottom - 12 * u, Color{0xffffff, 0.28f}, u);
        c.circle(mid, r.bottom - 6.5f * u, 3.8f * u, Color{0xb99a5a});
        c.line(mid - 2.6f * u, r.bottom - 5.2f * u, mid + 2.6f * u, r.bottom - 7.8f * u, Color{0x3a2c12}, 1.1f * u);
        // ガラスに斜めに映る光
        c.area({D2D1::Point2F(r.left + 10 * u, r.top + 3 * u), D2D1::Point2F(r.left + 62 * u, r.top + 3 * u),
                D2D1::Point2F(r.left + 30 * u, r.bottom - 3 * u), D2D1::Point2F(r.left + 4 * u, r.bottom - 3 * u)},
               r.bottom - 3 * u, Color{0xffffff, 0.22f});
        hw::letter(c, L"METER", at.left + 622 * u, at.top + 16 * u, 7.5f * u, kText);
        static const wchar_t* names[kMeters] = {L"GR", L"+8", L"+4", L"BYPASS"};
        const int chosen = meter();
        for (int i = 0; i < kMeters; ++i) {
            const D2D1_RECT_F& box = at.meters[i];
            const bool down = chosen == i;
            meterKeys_[i].draw(c, D2D1::RectF(box.left, box.top, box.left + 12 * u, box.bottom), down, pushed_ == kRatios + i, u);
            hw::letter(c, names[i], box.left + 17 * u, (box.top + box.bottom) / 2, 7.5f * u, down ? kAmber : kText, Align::Left);
        }
    }

    // 押し込まれているボタンは沈んで暗くなる。全押しは全部が沈む
    void drawButtons(Canvas& c, const Layout& at) {
        const float u = at.u;
        const int chosen = ratioOf(effect_.value(kRatio));
        static const wchar_t* names[kRatios] = {L"4", L"8", L"12", L"20", L"ALL"};
        hw::letter(c, L"RATIO", at.left + 400 * u, at.top + 16 * u, 7.5f * u, kText);
        for (int r = 0; r < kRatios; ++r) {
            const D2D1_RECT_F& box = at.ratios[r];
            const bool down = chosen == r || chosen == kAll;
            ratioKeys_[r].draw(c, D2D1::RectF(box.right - 12 * u, box.top, box.right, box.bottom), down, pushed_ == r, u);
            hw::letter(c, names[r], box.right - 17 * u, (box.top + box.bottom) / 2, 7.5f * u, down ? kAmber : kText, Align::Right);
        }
    }
    Effect& effect_;
    hw::Knobs knobs_;
    blend::Rack rack_;
    float needle_ = reduction(0);
    hw::PushKey ratioKeys_[kRatios], meterKeys_[kMeters];
    int pushed_ = -1;
    hw::Picture face_;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<Comp76Panel>(effect); }

}  // namespace dropa::fx::comp76
