// Dropa 76 Comp の画面。つや消しの黒い板に、回すつまみ、針のメーター、レシオの押しボタン
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "Comp76Layout.h"
#include "Comp76Panel.h"
#include "Logo.h"

namespace dropa::fx::comp76 {
namespace {

const Color kPlate{0x141518}, kPlateTop{0x1f2024}, kSlot{0x050506}, kText{0xe6e8eb}, kDim{0x8f939b}, kMark{0x52555d};
const Color kSkirt{0x24262b}, kCap{0x3c3f46}, kFace{0xe9e2cf}, kInk{0x2a2724}, kHot{0xc23b32};
const Color kRed{0xff4a4a}, kDark{0x3a1d1f}, kAmber{0xffb454}, kWhiteLine{0xffffff};
const Color kKey{0xb9bcc2}, kKeyDown{0x6d7077};
constexpr float kPi = 3.14159265f;

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
bool on(const Knob& k, float x, float y) { return std::hypot(x - k.x, y - k.y) <= k.radius * 1.35f; }
D2D1_POINT_2F polar(float x, float y, float r, float degrees) {
    return D2D1::Point2F(x + r * std::cos(degrees * kPi / 180), y + r * std::sin(degrees * kPi / 180));
}

// 針の振れ(0〜1)。GR は 0 が右で、下げるほど左。出力は VU(0VU = -18dBFS)
float reduction(float db) {
    const float left = std::pow(10.0f, -(std::min)(db, 30.0f) / 20.0f);
    return (left - 0.0316f) / (1.0f - 0.0316f) * 0.76f;
}
float volume(float vu) { return std::clamp(std::pow(10.0f, vu / 20.0f) / std::pow(10.0f, 3.0f / 20.0f), 0.0f, 1.08f); }

class Comp76Panel : public Panel {
public:
    explicit Comp76Panel(Effect& effect) : effect_(effect) {}
    ~Comp76Panel() override { release(); }

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        const float u = at.u;
        c.clear(kPlate);
        c.gradient(D2D1::RectF(0, 0, w, h * 0.6f), kPlateTop, kPlate);
        // ラックの耳とネジ穴
        for (float x : {18.0f, 652.0f})
            for (float y : {24.0f, 206.0f}) {
                c.fill(at.at(x - 7, y - 4, 14, 8), Color{0x8d9097}, 4 * u);
                c.circle(at.left + x * u, at.top + y * u, 3 * u, kSlot);
            }
        for (float x : {36.0f, 634.0f}) c.line(at.left + x * u, 0, at.left + x * u, h, Color{0x000000, 0.6f}, u);
        static const wchar_t* names[4] = {L"INPUT", L"OUTPUT", L"ATTACK", L"RELEASE"};
        for (int i = 0; i < 4; ++i) drawKnob(c, at.knobs[i], names[i], u);
        drawMeter(c, at);
        drawButtons(c, at);
        drawLogo(c, at.left + 452 * u, at.top + 166 * u, 0.72f * u);
        drawOver(c, at);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        for (int r = 0; r < kRatios; ++r)
            if (inside(at.ratios[r], x, y)) return set(kRatio, ratioValue(r));
        for (int v = 0; v < 2; ++v)
            if (inside(at.views[v], x, y)) return set(kView, v);
        if (inside(at.bypass, x, y)) return set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
        const Knob* k = knobAt(at, x, y);
        if (!k) return;
        held_ = k->id;
        lastY_ = y;
        effect_.beginEdit(held_);
    }
    // 上へ引くと右へ回る
    void drag(float, float y, float w, float h, bool fine) override {
        if (held_ < 0) return;
        const double step = (lastY_ - y) / (Layout(w, h).u * (fine ? 1600.0 : 200.0));
        lastY_ = y;
        effect_.performEdit(held_, std::clamp(effect_.value(held_) + step, 0.0, 1.0));
    }
    void release() override {
        if (held_ >= 0) effect_.endEdit(held_);
        held_ = -1;
    }
    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (const Knob* k = knobAt(at, x, y)) set(k->id, params()[k->id].initial);
    }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        if (const Knob* k = knobAt(at, x, y)) set(k->id, std::clamp(effect_.value(k->id) + steps * (fine ? 0.005 : 0.04), 0.0, 1.0));
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        for (const D2D1_RECT_F& r : at.ratios)
            if (inside(r, x, y)) return IDC_HAND;
        if (inside(at.bypass, x, y) || inside(at.views[0], x, y) || inside(at.views[1], x, y)) return IDC_HAND;
        return knobAt(at, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    static const Knob* knobAt(const Layout& at, float x, float y) {
        for (const Knob& k : at.knobs)
            if (on(k, x, y)) return &k;
        return nullptr;
    }
    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }

    void drawKnob(Canvas& c, const Knob& k, const wchar_t* name, float u) {
        const bool big = k.radius > 24 * u;
        const float ring = k.radius + (big ? 9 : 6) * u;
        const int marks = big ? 13 : 7;
        for (int m = 0; m < marks; ++m) {
            const float a = 135.0f + 270.0f * m / (marks - 1);
            const bool labelled = big ? m % 3 == 0 : m == 0 || m == marks - 1;
            const D2D1_POINT_2F from = polar(k.x, k.y, ring - 3 * u, a), to = polar(k.x, k.y, ring + (labelled ? u : 0), a);
            c.line(from.x, from.y, to.x, to.y, labelled ? kDim : kMark, u);
            if (!labelled) continue;
            const double plain = params()[k.id].plain(static_cast<double>(m) / (marks - 1));
            wchar_t number[8];
            std::swprintf(number, 8, L"%.0f", std::abs(plain) < 0.5 ? 0.0 : plain);
            const D2D1_POINT_2F p = polar(k.x, k.y, ring + 10 * u, a);
            c.text(number, D2D1::RectF(p.x - 12 * u, p.y - 6 * u, p.x + 12 * u, p.y + 6 * u), 8.5f * u, kDim);
        }
        const float a = 135.0f + 270.0f * static_cast<float>(effect_.value(k.id));
        c.circle(k.x, k.y + 4 * u, k.radius, Color{0x000000, 0.5f});
        c.circle(k.x, k.y, k.radius, kSkirt);
        // 握る所の刻み
        for (int n = 0; n < 36; ++n) {
            const D2D1_POINT_2F from = polar(k.x, k.y, k.radius * 0.84f, a + n * 10), to = polar(k.x, k.y, k.radius * 0.99f, a + n * 10);
            c.line(from.x, from.y, to.x, to.y, kSlot, (big ? 2.0f : 1.2f) * u);
        }
        c.circle(k.x, k.y, k.radius * 0.8f, kCap);
        // 銀の中心
        c.circle(k.x, k.y, k.radius * 0.58f, Color{0x8d9097});
        c.circle(k.x, k.y - k.radius * 0.03f, k.radius * 0.54f, Color{0xc4c7cd});
        c.circle(k.x, k.y - k.radius * 0.07f, k.radius * 0.40f, Color{0xd9dce1});
        const D2D1_POINT_2F from = polar(k.x, k.y, k.radius * 0.6f, a), to = polar(k.x, k.y, k.radius * 0.97f, a);
        c.line(from.x, from.y, to.x, to.y, kWhiteLine, (big ? 2.6f : 2.0f) * u);
        const float lift = ring + (big ? 30 : 24) * u;
        c.text(name, D2D1::RectF(k.x - 45 * u, k.y - lift, k.x + 45 * u, k.y - lift + 13 * u), 10 * u, kText, Align::Center, true);
    }

    void drawMeter(Canvas& c, const Layout& at) {
        const float u = at.u;
        const D2D1_RECT_F& r = at.meter;
        const bool output = effect_.value(kView) >= 0.5;
        const float down = effect_.history().takeMeter(0), peak = effect_.history().takeMeter(1);
        const float vu = peak > 0 ? 20.0f * std::log10(peak / 1.4142f) + 18.0f : -60.0f;
        const float want = output ? volume(vu) : reduction(down);
        needle_ += (want - needle_) * 0.35f;  // 針の重さ
        c.fill(D2D1::RectF(r.left - 4 * u, r.top - 4 * u, r.right + 4 * u, r.bottom + 4 * u), kSlot, 8 * u);
        c.gradient(r, kFace, Color{0xd6cdb4}, 5 * u);
        const float x = (r.left + r.right) / 2, y = r.bottom + 20 * u, reach = 92 * u;
        const auto angle = [](float t) { return -132.0f + 84.0f * t; };
        c.arc(x, y, reach, angle(0), angle(1), kInk, 1.2f * u);
        const auto mark = [&](float t, const wchar_t* name, bool hot) {
            const D2D1_POINT_2F a = polar(x, y, reach, angle(t)), b = polar(x, y, reach + 6 * u, angle(t));
            c.line(a.x, a.y, b.x, b.y, hot ? kHot : kInk, 1.2f * u);
            const D2D1_POINT_2F p = polar(x, y, reach + 14 * u, angle(t));
            c.text(name, D2D1::RectF(p.x - 12 * u, p.y - 6 * u, p.x + 12 * u, p.y + 6 * u), 8.5f * u, hot ? kHot : kInk);
        };
        if (output) {
            static const std::pair<float, const wchar_t*> marks[] = {{-20, L"-20"}, {-10, L"-10"}, {-5, L"-5"}, {-2, L"-2"}, {0, L"0"}, {3, L"+3"}};
            for (const auto& [db, name] : marks) mark(volume(db), name, db > 0);
            c.arc(x, y, reach + 2 * u, angle(volume(0)), angle(1), kHot, 3 * u);
        } else {
            static const std::pair<float, const wchar_t*> marks[] = {{20, L"20"}, {10, L"10"}, {7, L"7"}, {5, L"5"}, {3, L"3"}, {1, L"1"}, {0, L"0"}};
            for (const auto& [db, name] : marks) mark(reduction(db), name, false);
        }
        c.text(output ? L"VU" : L"GR", D2D1::RectF(r.left, r.bottom - 46 * u, r.right, r.bottom - 30 * u), 12 * u, kInk, Align::Center, true);
        const D2D1_POINT_2F from = polar(x, y, 30 * u, angle(needle_)), tip = polar(x, y, reach + 4 * u, angle(needle_));
        c.line(from.x, from.y, tip.x, tip.y, kHot, 1.6f * u);
        c.text(L"METER", at.at(596, 40, 52, 13), 9 * u, kText, Align::Center, true);
        static const wchar_t* views[2] = {L"GR", L"VU"};
        for (int v = 0; v < 2; ++v) {
            key(c, at.views[v], 18 * u, (v == 1) == output, views[v], u);
        }
    }

    // 押し込まれているボタンは沈んで暗くなる。全押しは全部が沈む
    void drawButtons(Canvas& c, const Layout& at) {
        const float u = at.u;
        const int chosen = ratioOf(effect_.value(kRatio));
        static const wchar_t* names[kRatios] = {L"4", L"8", L"12", L"20", L"ALL"};
        c.text(L"RATIO", at.at(366, 26, 52, 13), 10 * u, kText, Align::Center, true);
        for (int r = 0; r < kRatios; ++r) key(c, at.ratios[r], 26 * u, chosen == r || chosen == kAll, names[r], u);
        const bool bypass = effect_.value(kBypass) >= 0.5;
        button(c, at.bypass, bypass, u);
        c.text(L"BYPASS", at.at(596, 148, 52, 13), 9 * u, bypass ? kAmber : kText, Align::Center, true);
    }
    static void button(Canvas& c, const D2D1_RECT_F& r, bool down, float u) {
        const float sunk = down ? 2 * u : 0.0f;
        c.fill(D2D1::RectF(r.left - u, r.top - u, r.right + u, r.bottom + 2 * u), kSlot, 2 * u);
        const D2D1_RECT_F cap = D2D1::RectF(r.left + u, r.top + sunk, r.right - u, r.bottom - 3 * u + sunk);
        c.fill(cap, down ? kKeyDown : kKey, u);
        if (!down) c.line(cap.left + 2 * u, cap.top + u, cap.right - 2 * u, cap.top + u, Color{0xffffff, 0.6f}, u);
    }
    // 何も書いていないボタンと、その隣の字。選んだ物は字も明るくなる
    static void key(Canvas& c, const D2D1_RECT_F& r, float wide, bool down, const wchar_t* name, float u) {
        button(c, D2D1::RectF(r.left, r.top, r.left + wide, r.bottom), down, u);
        c.text(name, D2D1::RectF(r.left + wide + 5 * u, r.top, r.right + 6 * u, r.bottom), 10 * u, down ? kAmber : kDim,
               Align::Left, true);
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
        if (lit) c.circle(x, y, 7 * u, Color{kRed.rgb, 0.2f});
        c.circle(x, y, 3.5f * u, lit ? kRed : kDark);
        c.text(L"OVER", D2D1::RectF(x + 7 * u, at.over.top, at.over.right, at.over.bottom), 9 * u, lit ? kText : kDim, Align::Left);
    }

    Effect& effect_;
    float needle_ = reduction(0);
    unsigned overs_ = 0;
    ULONGLONG until_ = 0;
    int held_ = -1;
    float lastY_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<Comp76Panel>(effect); }

}  // namespace dropa::fx::comp76
