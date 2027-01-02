// Dropa 76 Comp の画面。上は黒い板のコンプ、下は別の色のミキサー。音の通り道は塗装を削った筋で描く
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <initializer_list>
#include <vector>

#include "Comp76Layout.h"
#include "Comp76Panel.h"
#include "Logo.h"

namespace dropa::fx::comp76 {
namespace {

const Color kPlate{0x141518}, kPlateTop{0x1f2024}, kSlot{0x050506}, kText{0xe6e8eb}, kDim{0x8f939b}, kMark{0x52555d};
const Color kSkirt{0x24262b}, kCap{0x3c3f46}, kFace{0xe9e2cf}, kInk{0x2a2724}, kHot{0xc23b32};
const Color kRed{0xff4a4a}, kDark{0x3a1d1f}, kAmber{0xffb454}, kWhiteLine{0xffffff};
const Color kKey{0xb9bcc2}, kKeyDown{0x6d7077};
const Color kLower{0x2c3b46}, kLowerTop{0x384a57}, kBare{0xaeb2b8};
const Color kGreen{0x5ad17a}, kYellow{0xe8c14a};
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
        drawPlates(c, at, w, h);
        drawWires(c, at);
        static const wchar_t* names[9] = {L"INPUT",       L"OUTPUT",     L"ATTACK",   L"RELEASE", L"SEND",
                                          L"TRANSFORMER", L"SATURATION", L"PRESSURE", L"TRUE OUT"};
        for (int i = 0; i < 9; ++i) drawKnob(c, at.knobs[i], names[i], u);
        drawMeter(c, at);
        drawButtons(c, at);
        drawLevels(c, at);
        drawLogo(c, at.left + 452 * u, at.top + 174 * u, 0.72f * u);
        drawOver(c, at);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        for (int r = 0; r < kRatios; ++r)
            if (inside(at.ratios[r], x, y)) return set(kRatio, ratioValue(r));
        for (int v = 0; v < 2; ++v)
            if (inside(at.views[v], x, y)) return set(kView, v);
        if (inside(at.bypass, x, y)) return set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
        if (inside(at.automatic, x, y)) return set(kAuto, effect_.value(kAuto) >= 0.5 ? 0.0 : 1.0);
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
        if (inside(at.bypass, x, y) || inside(at.automatic, x, y) || inside(at.views[0], x, y) || inside(at.views[1], x, y)) return IDC_HAND;
        return knobAt(at, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    // 下の3つは、SEND が 0 の間は触れない
    bool usable(int id) const { return id < kTransformer || id > kPressure || effect_.value(kSend) > 0.0; }
    const Knob* knobAt(const Layout& at, float x, float y) const {
        for (const Knob& k : at.knobs)
            if (usable(k.id) && on(k, x, y)) return &k;
        return nullptr;
    }
    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }

    // 上の板と下の板。耳のネジと、下へ続く枠
    void drawPlates(Canvas& c, const Layout& at, float w, float h) {
        const float u = at.u, seam = at.top + 240 * u;
        c.gradient(D2D1::RectF(0, 0, w, seam * 0.6f), kPlateTop, kPlate);
        c.gradient(D2D1::RectF(0, seam, w, h), kLowerTop, kLower);
        c.line(0, seam, w, seam, Color{0x000000, 0.85f}, 3 * u);
        c.line(0, seam + 2.5f * u, w, seam + 2.5f * u, Color{0xffffff, 0.14f}, u);
        for (float x : {36.0f, 634.0f}) c.line(at.left + x * u, 0, at.left + x * u, h, Color{0x000000, 0.5f}, u);
        for (float x : {18.0f, 652.0f})
            for (float y : {24.0f, 216.0f, 264.0f, 346.0f}) {
                c.fill(at.at(x - 7, y - 4, 14, 8), Color{0x8d9097}, 4 * u);
                c.circle(at.left + x * u, at.top + y * u, 3 * u, kSlot);
            }
    }
    // 塗装を削って地金が出た筋
    static void scrape(Canvas& c, const Layout& at, std::initializer_list<std::pair<float, float>> path) {
        const float u = at.u;
        std::vector<D2D1_POINT_2F> line, above, below;
        for (const auto& [x, y] : path) {
            line.push_back(D2D1::Point2F(at.left + x * u, at.top + y * u));
            above.push_back(D2D1::Point2F(at.left + (x - 0.8f) * u, at.top + (y - 0.8f) * u));
            below.push_back(D2D1::Point2F(at.left + (x + 0.8f) * u, at.top + (y + 0.8f) * u));
        }
        c.curve(above, Color{0x000000, 0.75f}, 3.6f * u);  // 削り口の影
        c.curve(below, Color{0xffffff, 0.22f}, 3.6f * u);  // 光の当たる縁
        c.curve(line, kBare, 3.0f * u);
        // 地金の細かい傷
        unsigned seed = 7;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const float dx = line[i].x - line[i - 1].x, dy = line[i].y - line[i - 1].y, length = std::hypot(dx, dy);
            if (length < u) continue;
            for (float d = 2 * u; d < length - 3 * u; d += 3.5f * u) {
                seed = seed * 1103515245u + 12345u;
                const float side = (static_cast<int>(seed >> 16 & 7) - 3.5f) * 0.28f * u;
                const float x = line[i - 1].x + dx * d / length - dy / length * side;
                const float y = line[i - 1].y + dy * d / length + dx / length * side;
                const Color scratch = seed >> 20 & 1 ? Color{0xffffff, 0.55f} : Color{0x3a3d42, 0.5f};
                c.line(x, y, x + dx / length * 2.5f * u, y + dy / length * 2.5f * u, scratch, 0.7f * u);
            }
        }
    }
    void drawWires(Canvas& c, const Layout& at) {
        scrape(c, at, {{100, 170}, {100, 202}, {149, 202}});                          // 入力から SEND
        scrape(c, at, {{164, 217}, {164, 260}, {52, 260}, {52, 316}, {381, 316}});  // SEND から下の段
        scrape(c, at, {{228, 170}, {228, 260}, {348, 260}, {348, 316}});             // コンプの出口が合流
        scrape(c, at, {{427, 316}, {490, 316}});                                     // TRUE OUT からメーター
    }

    void drawKnob(Canvas& c, const Knob& k, const wchar_t* name, float u) {
        const bool big = k.radius > 30 * u, numbered = k.id <= kRelease;
        const float ring = k.radius + (big ? 9 : 6) * u;
        const int marks = big ? 13 : 7;
        for (int m = 0; m < marks; ++m) {
            const float a = 135.0f + 270.0f * m / (marks - 1);
            const bool labelled = numbered && (big ? m % 3 == 0 : m == 0 || m == marks - 1);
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
        if (!usable(k.id)) c.circle(k.x, k.y + u, k.radius + 2 * u, Color{kLower.rgb, 0.7f});
        // 名前は、上の段は上、SEND は右、下の段は下
        const float lift = ring + (big ? 30 : 24) * u;
        const D2D1_RECT_F place = k.id == kSend ? D2D1::RectF(k.x + 20 * u, k.y - 7 * u, k.x + 62 * u, k.y + 7 * u)
                                  : k.id > kSend ? D2D1::RectF(k.x - 45 * u, k.y + 32 * u, k.x + 45 * u, k.y + 46 * u)
                                                 : D2D1::RectF(k.x - 45 * u, k.y - lift, k.x + 45 * u, k.y - lift + 13 * u);
        c.text(name, place, 10 * u, usable(k.id) ? kText : kDim, Align::Center, true);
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
        for (int r = 0; r < kRatios; ++r) key(c, at.ratios[r], 17 * u, chosen == r || chosen == kAll, names[r], u);
        const bool bypass = effect_.value(kBypass) >= 0.5;
        button(c, at.bypass, bypass, u);
        c.text(L"BYPASS", at.at(596, 148, 52, 13), 9 * u, bypass ? kAmber : kText, Align::Center, true);
    }
    // 左右の出力を並んだ明かりで出し、一番大きかった値を数字にする
    void drawLevels(Canvas& c, const Layout& at) {
        const float u = at.u;
        const D2D1_RECT_F& r = at.levels;
        c.fill(D2D1::RectF(r.left - 3 * u, r.top - 3 * u, r.right + 3 * u, r.bottom + 3 * u), kSlot, 4 * u);
        const ULONGLONG now = GetTickCount64();
        float most = -100.0f;
        for (int ch = 0; ch < 2; ++ch) {
            const float peak = effect_.history().takeMeter(2 + ch);
            const float db = peak > 0 ? 20.0f * std::log10(peak) : -100.0f;
            shown_[ch] = (std::max)(db, shown_[ch] - 1.2f);
            most = (std::max)(most, db);
            constexpr int kDots = 24;
            const float wide = (r.right - r.left - 8 * u) / kDots, y = r.top + (6 + ch * 9) * u;
            for (int i = 0; i < kDots; ++i) {
                const float mark = -48.0f + 2.0f * i, x = r.left + 4 * u + wide * i;
                const Color colour = mark >= -2 ? kRed : mark >= -12 ? kYellow : kGreen;
                c.fill(D2D1::RectF(x, y, x + wide - u, y + 7 * u), Color{colour.rgb, shown_[ch] >= mark ? 1.0f : 0.13f});
            }
        }
        if (most >= held_db_ || now > holdUntil_) {
            held_db_ = most;
            holdUntil_ = now + 1500;
        }
        wchar_t value[24] = L"-\u221e dB";
        if (held_db_ > -90.0f) std::swprintf(value, 24, L"%.1f dB", held_db_);
        c.text(value, D2D1::RectF(r.left, r.top + 28 * u, r.right - 5 * u, r.bottom - 2 * u), 11 * u,
               held_db_ > 0 ? kRed : kText, Align::Right, true);
        const bool automatic = effect_.value(kAuto) >= 0.5;
        button(c, at.automatic, automatic, u);
        const float x = (at.automatic.left + at.automatic.right) / 2;
        c.text(L"AUTO", D2D1::RectF(x - 24 * u, at.automatic.top - 18 * u, x + 24 * u, at.automatic.top - 5 * u), 10 * u,
               automatic ? kAmber : kText, Align::Center, true);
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
        const float x = (at.over.left + at.over.right) / 2, y = at.over.top + 10 * u;
        if (lit) c.circle(x, y, 7 * u, Color{kRed.rgb, 0.2f});
        c.circle(x, y, 3.5f * u, lit ? kRed : kDark);
        c.text(L"OVER", D2D1::RectF(x - 18 * u, y + 9 * u, x + 18 * u, y + 21 * u), 9 * u, lit ? kText : kDim);
    }

    Effect& effect_;
    float needle_ = reduction(0);
    float shown_[2] = {-100.0f, -100.0f}, held_db_ = -100.0f;
    ULONGLONG holdUntil_ = 0;
    unsigned overs_ = 0;
    ULONGLONG until_ = 0;
    int held_ = -1;
    float lastY_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<Comp76Panel>(effect); }

}  // namespace dropa::fx::comp76
