// Dropa 76 Comp の画面。上は黒い板のコンプ、下は別の色のミキサー。音の通り道は塗装を削った筋で描く
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <initializer_list>
#include <vector>

#include "Comp76Art.h"
#include "Lettering.h"
#include "Comp76Layout.h"
#include "Comp76Panel.h"
#include "PushKey.h"
#include "Logo.h"

namespace dropa::fx::comp76 {
namespace {

const Color kPlate{0x141518}, kPlateTop{0x1f2024}, kSlot{0x050506}, kText{0xe6e8eb}, kDim{0x8f939b}, kMark{0x52555d};
const Color kInk{0x2a2724}, kHot{0xc23b32};
const Color kRed{0xff4a4a}, kAmber{0xffb454};
const Color kGreen{0x5ad17a}, kYellow{0xe8c14a};
constexpr float kPi = 3.14159265f;

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
bool on(const Knob& k, float x, float y) { return std::hypot(x - k.x, y - k.y) <= k.radius * 1.35f; }
D2D1_POINT_2F polar(float x, float y, float r, float degrees) {
    return D2D1::Point2F(x + r * std::cos(degrees * kPi / 180), y + r * std::sin(degrees * kPi / 180));
}

// 針の振れ(0〜1)。GR は 0 が右で、下げるほど左。出力は VU(0VU は +4 で -18dBFS、+8 で -14dBFS)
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
        drawFace(c, at, w, h);
        static const wchar_t* names[9] = {L"INPUT",       L"OUTPUT",     L"ATTACK",   L"RELEASE", L"MIX",
                                          L"TRANSFORMER", L"SATURATION", L"PRESSURE", L"TRUE OUT"};
        for (int i = 0; i < 9; ++i) drawKnob(c, at.knobs[i], names[i], u);
        drawMeter(c, at);
        drawButtons(c, at);
        drawLevels(c, at);
        drawLogo(c, at.left + 452 * u, at.top + 127 * u, 0.72f * u);
        drawBlendLogo(c, at.left + 588 * u, at.top + 276 * u, 0.55f * u);
        drawOver(c, at);
        letter(c, L"IN", at.left + 70 * u, at.top + 246 * u, 7.5f * u, kText);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        for (int r = 0; r < kRatios; ++r)
            if (inside(at.ratios[r], x, y)) {
                pushed_ = r;
                return set(kRatio, ratioValue(r));
            }
        for (int i = 0; i < kMeters; ++i)
            if (inside(at.meters[i], x, y)) {
                pushed_ = kRatios + i;
                return turn(i);
            }
        if (inside(at.automatic, x, y)) {
            pushed_ = kAutoKey;
            return set(kAuto, effect_.value(kAuto) >= 0.5 ? 0.0 : 1.0);
        }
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
        pushed_ = -1;
        if (held_ >= 0) effect_.endEdit(held_);
        held_ = -1;
    }
    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (const Knob* k = knobAt(at, x, y)) set(k->id, params()[k->id].initial);
    }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        for (const D2D1_RECT_F& r : at.meters)
            if (inside(r, x, y)) return turn(std::clamp(meter() + (steps > 0 ? -1 : 1), 0, kMeters - 1));
        if (const Knob* k = knobAt(at, x, y)) set(k->id, std::clamp(effect_.value(k->id) + steps * (fine ? 0.005 : 0.04), 0.0, 1.0));
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        for (const D2D1_RECT_F& r : at.ratios)
            if (inside(r, x, y)) return IDC_HAND;
        if (inside(at.automatic, x, y)) return IDC_HAND;
        for (const D2D1_RECT_F& r : at.meters)
            if (inside(r, x, y)) return IDC_HAND;
        return knobAt(at, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    // METER のボタンは上から GR、+8、+4、BYPASS(かけない)
    static constexpr int kMeters = 4, kAutoKey = kRatios + kMeters;
    int meter() const { return effect_.value(kBypass) >= 0.5 ? 3 : static_cast<int>(std::lround(effect_.value(kView) * 2)); }
    void turn(int i) {
        if (i == meter()) return;
        if (i < 3) set(kView, i / 2.0);
        set(kBypass, i == 3 ? 1.0 : 0.0);
    }
    // 下の3つは、MIX が 0 の間は触れない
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

    // 面は大きさが変わった時だけ塗り直す
    void drawFace(Canvas& c, const Layout& at, float w, float h) {
        const int width = static_cast<int>(std::lround(w)), height = static_cast<int>(std::lround(h));
        if (face_.width != width || face_.height != height) face_ = paintFace(width, height, at.u, at.left, at.top);
        c.image(face_.pixels, face_.width, face_.height, D2D1::RectF(0, 0, w, h));
    }
    // つまみは、回した時と大きさが変わった時だけ塗り直す
    void drawCap(Canvas& c, const Knob& k, float u) {
        Painted& p = caps_[k.id > kRelease ? k.id - kSend + 4 : k.id];
        const double value = effect_.value(k.id);
        const bool dim = !usable(k.id);
        if (p.radius != k.radius || p.value != value || p.dim != dim) {
            const Cap cap = k.radius > 30 * u ? Cap::Big : k.id >= kSend ? Cap::Lower : Cap::Small;
            p = {k.radius, value, dim, paintKnob(k.radius, value, cap, dim)};
        }
        const float left = k.x - p.picture.width / 2.0f, top = k.y - p.picture.height / 2.0f;
        c.image(p.picture.pixels, p.picture.width, p.picture.height,
                D2D1::RectF(left, top, left + p.picture.width, top + p.picture.height));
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
            letter(c, number, p.x, p.y, 7.5f * u, kDim, Align::Center, 0.85f);
        }
        drawCap(c, k, u);
        // 実機と同じで、ATTACK の名前だけ上。ほかは胴の下
        const float gap = k.radius + (big ? 19.0f : 16.0f) * u;
        letter(c, name, k.x, k.id == kAttack ? k.y - gap : k.y + gap, 7 * u, usable(k.id) ? kText : kDim);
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
            const D2D1_POINT_2F a = polar(x, y, reach, angle(t)), b = polar(x, y, reach + 6 * u, angle(t));
            c.line(a.x, a.y, b.x, b.y, hot ? kHot : kInk, 1.2f * u);
            const D2D1_POINT_2F p = polar(x, y, reach + 14 * u, angle(t));
            letter(c, name, p.x, p.y, 7.5f * u, hot ? kHot : kInk);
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
            const D2D1_POINT_2F a = polar(x, y, reach, angle(t)), b = polar(x, y, reach + 3 * u, angle(t));
            c.line(a.x, a.y, b.x, b.y, hot ? kHot : kInk, 0.7f * u);
        };
        if (output)
            for (int db = -9; db <= 3; ++db) tick(volume(static_cast<float>(db)), db > 0);
        else
            for (int db = 1; db <= 19; ++db) tick(reduction(static_cast<float>(db)), false);
        letter(c, output ? L"VU" : L"GR", (r.left + r.right) / 2, r.bottom - 26 * u, 9 * u, kInk);
        const D2D1_POINT_2F from = polar(x, y, 58 * u, angle(needle_)), tip = polar(x, y, reach + 4 * u, angle(needle_));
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
        letter(c, L"METER", at.left + 622 * u, at.top + 16 * u, 7.5f * u, kText);
        static const wchar_t* names[kMeters] = {L"GR", L"+8", L"+4", L"BYPASS"};
        const int chosen = meter();
        for (int i = 0; i < kMeters; ++i) {
            const D2D1_RECT_F& box = at.meters[i];
            const bool down = chosen == i;
            meterKeys_[i].draw(c, D2D1::RectF(box.left, box.top, box.left + 12 * u, box.bottom), down, pushed_ == kRatios + i, u);
            letter(c, names[i], box.left + 17 * u, (box.top + box.bottom) / 2, 7.5f * u, down ? kAmber : kText, Align::Left);
        }
    }

    // 押し込まれているボタンは沈んで暗くなる。全押しは全部が沈む
    void drawButtons(Canvas& c, const Layout& at) {
        const float u = at.u;
        const int chosen = ratioOf(effect_.value(kRatio));
        static const wchar_t* names[kRatios] = {L"4", L"8", L"12", L"20", L"ALL"};
        letter(c, L"RATIO", at.left + 400 * u, at.top + 16 * u, 7.5f * u, kText);
        for (int r = 0; r < kRatios; ++r) {
            const D2D1_RECT_F& box = at.ratios[r];
            const bool down = chosen == r || chosen == kAll;
            ratioKeys_[r].draw(c, D2D1::RectF(box.right - 12 * u, box.top, box.right, box.bottom), down, pushed_ == r, u);
            letter(c, names[r], box.right - 17 * u, (box.top + box.bottom) / 2, 7.5f * u, down ? kAmber : kText, Align::Right);
        }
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
        // 明かりの下の目盛り
        for (int mark : {-48, -36, -24, -12, 0}) {
            const float x = r.left + 4 * u + (r.right - r.left - 8 * u) / 24 * (mark + 48) / 2;
            c.line(x, r.top + 23 * u, x, r.top + 25 * u, kDim, 0.8f * u);
            wchar_t number[8];
            std::swprintf(number, 8, L"%d", std::abs(mark));
            letter(c, number, x + (mark == -48 ? 3 * u : 0), r.top + 29 * u, 4.8f * u, kDim);
        }
        wchar_t value[24] = L"-~ dB";
        if (held_db_ > -90.0f) std::swprintf(value, 24, L"%.1f dB", held_db_);
        letter(c, value, r.right - 7 * u, r.top + 40 * u, 8 * u, held_db_ > 0 ? kRed : kText, Align::Right);
        const bool automatic = effect_.value(kAuto) >= 0.5;
        autoKey_.draw(c, at.automatic, automatic, pushed_ == kAutoKey, u);
        const float x = (at.automatic.left + at.automatic.right) / 2;
        letter(c, L"AUTO", x, at.automatic.top - 10 * u, 7.5f * u, automatic ? kAmber : kText);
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
        const float radius = 6.0f * u;
        if (lampRadius_ != radius || lampLit_ != lit) {
            lamp_ = paintLamp(radius, lit);
            lampRadius_ = radius;
            lampLit_ = lit;
        }
        const float left = x - lamp_.width / 2.0f, top = y - lamp_.height / 2.0f;
        c.image(lamp_.pixels, lamp_.width, lamp_.height, D2D1::RectF(left, top, left + lamp_.width, top + lamp_.height));
        letter(c, L"OVER", x, y + 19 * u, 7.5f * u, lit ? kText : kDim);
    }

    Effect& effect_;
    float needle_ = reduction(0);
    float shown_[2] = {-100.0f, -100.0f}, held_db_ = -100.0f;
    ULONGLONG holdUntil_ = 0;
    struct Painted {
        float radius = 0;
        double value = 0;
        bool dim = false;
        Picture picture;
    };
    Painted caps_[9];
    PushKey ratioKeys_[kRatios], meterKeys_[kMeters], autoKey_;
    int pushed_ = -1;
    Picture face_, lamp_;
    float lampRadius_ = 0;
    bool lampLit_ = false;
    unsigned overs_ = 0;
    ULONGLONG until_ = 0;
    int held_ = -1;
    float lastY_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<Comp76Panel>(effect); }

}  // namespace dropa::fx::comp76
