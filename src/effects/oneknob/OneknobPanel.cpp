// Dropa Oneknob Comp の画面。つや消しの黒に大きなつまみ1つ。
// 外側の輪が今下げている量で伸び縮みし、下の4つの灯りが回っている段の数を示す
#include <windows.h>

#include <cmath>
#include <cstdio>

#include "OneknobLayout.h"
#include "OneknobPanel.h"
#include "OneknobParams.h"

namespace dropa::fx::oneknob {
namespace {

constexpr unsigned kText = 0xd9d9d6, kDim = 0x74767a, kTrack = 0x26272b, kAmber = 0xe8a24a, kHot = 0xe4663f;
constexpr float kFrom = 135.0f, kSweep = 270.0f;

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
unsigned blend(unsigned a, unsigned b, double t) {
    unsigned out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const double from = (a >> shift) & 255, to = (b >> shift) & 255;
        out |= static_cast<unsigned>(from + (to - from) * std::clamp(t, 0.0, 1.0)) << shift;
    }
    return out;
}

class OneknobPanel : public Panel {
public:
    explicit OneknobPanel(Effect& effect) : effect_(effect) {}

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        const float u = at.u;
        follow();
        c.clear({0x101113});
        c.gradient(at.at(0, 0, kViewWidth, kViewHeight), {0x1a1b1e}, {0x121316});
        c.text(L"DROPA", at.at(24, 18, 120, 24), 15 * u, {kText}, Align::Left, true);
        c.text(L"ONEKNOB COMP", at.at(88, 18, 200, 24), 15 * u, {kDim}, Align::Left);
        drawMeter(c, at, 20, in_);
        drawMeter(c, at, 334, out_);

        const double amount = effect_.value(kAmount);
        const bool off = effect_.value(kBypass) >= 0.5;
        const unsigned tone = off ? kDim : blend(kAmber, kHot, (amount - 0.5) * 2);
        // 下げている量の輪。上から左右に開くように伸びる(24dB で下まで)
        const float ring = at.knob + 34 * u, spread = static_cast<float>(std::clamp(down_ / 24.0, 0.0, 1.0)) * 150.0f;
        c.arc(at.x, at.y, ring, 120, 420, {kTrack}, 3 * u);
        if (spread > 0.5f) {
            c.arc(at.x, at.y, ring, 270 - spread, 270 + spread, {kText, 0.14f}, 11 * u);
            c.arc(at.x, at.y, ring, 270 - spread, 270 + spread, {kText, off ? 0.3f : 0.9f}, 3 * u);
        }
        // つまみの周りの値の弧と目盛り
        const float arc = at.knob + 16 * u, angle = kFrom + kSweep * static_cast<float>(amount);
        c.arc(at.x, at.y, arc, kFrom, kFrom + kSweep, {kTrack}, 7 * u);
        if (amount > 0.002) c.arc(at.x, at.y, arc, kFrom, angle, {tone}, 7 * u);
        for (int i = 0; i <= kStages; ++i) {
            const double rad = (kFrom + kSweep * i / kStages) * 3.14159265 / 180;
            c.circle(at.x + static_cast<float>(std::cos(rad)) * (arc + 9 * u), at.y + static_cast<float>(std::sin(rad)) * (arc + 9 * u),
                     1.5f * u, {kDim});
        }
        // つまみ本体。音を下げた分だけわずかに沈む
        const float body = at.knob - static_cast<float>((std::min)(down_, 24.0) / 24.0) * 3 * u;
        c.circle(at.x, at.y + 7 * u, body + 2 * u, {0x000000, 0.45f});
        c.circle(at.x, at.y, body, {0x2d2f33});
        c.circle(at.x, at.y + 1 * u, body - 2 * u, {0x202125});
        c.circle(at.x, at.y, body - 12 * u, {0x28292e});
        const double rad = angle * 3.14159265 / 180;
        const float cosine = static_cast<float>(std::cos(rad)), sine = static_cast<float>(std::sin(rad));
        c.line(at.x + cosine * (body - 30 * u), at.y + sine * (body - 30 * u), at.x + cosine * (body - 10 * u),
               at.y + sine * (body - 10 * u), {tone}, 6 * u);
        wchar_t number[8];
        std::swprintf(number, 8, L"%d", static_cast<int>(std::lround(amount * 100)));
        c.text(number, D2D1::RectF(at.x - 60 * u, at.y - 30 * u, at.x + 60 * u, at.y + 30 * u), 42 * u, {kText});

        // 段の灯り
        for (int k = 0; k < kStages; ++k) {
            const double lit = off ? 0 : stageAmount(amount, k);
            const D2D1_RECT_F pip = at.at(124.0f + k * 29, 320, 25, 5);
            c.fill(pip, {kTrack}, 2.5f * u);
            if (lit > 0) c.fill(pip, {tone, static_cast<float>(0.25 + 0.75 * lit)}, 2.5f * u);
        }

        const bool ott = effect_.value(kOtt) >= 0.5, soft = effect_.value(kSoftHigh) >= 0.5;
        c.fill(at.at(34, 352, 196, 38), {0x0b0c0d}, 9 * u);
        const D2D1_RECT_F on = ott ? at.ott : at.natural;
        c.fill(D2D1::RectF(on.left + 3 * u, on.top + 3 * u, on.right - 3 * u, on.bottom - 3 * u), {0x2f3136}, 7 * u);
        c.text(L"NATURAL", at.natural, 13 * u, {ott ? kDim : kText}, Align::Center, true);
        c.text(L"OTT", at.ott, 13 * u, {ott ? kAmber : kDim}, Align::Center, true);
        // 高い所をやわらげるボタン。右が下がる線
        c.fill(at.soft, {soft ? 0x2f3136u : 0x0b0c0du}, 9 * u);
        const Color mark{soft ? kAmber : kDim};
        c.text(L"HI", at.at(268, 352, 24, 38), 13 * u, mark, Align::Center, true);
        std::vector<D2D1_POINT_2F> shelf;
        for (int i = 0; i <= 12; ++i) {
            const float t = i / 12.0f, s = t * t * (3 - 2 * t);
            shelf.push_back(D2D1::Point2F(at.left + (295 + 22 * t) * u, at.top + (365 + 12 * s) * u));
        }
        c.curve(shelf, mark, 2.2f * u);
        c.text(L"BYPASS", at.at(280, 18, 60, 24), 11 * u, {off ? kAmber : kDim}, Align::Right, true);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (at.onKnob(x, y)) {
            dragging_ = true;
            from_ = y;
            value_ = effect_.value(kAmount);
            effect_.beginEdit(kAmount);
        } else if (inside(at.natural, x, y))
            set(kOtt, 0);
        else if (inside(at.ott, x, y))
            set(kOtt, 1);
        else if (inside(at.soft, x, y))
            set(kSoftHigh, effect_.value(kSoftHigh) >= 0.5 ? 0 : 1);
        else if (inside(at.at(280, 18, 60, 24), x, y))
            set(kBypass, effect_.value(kBypass) >= 0.5 ? 0 : 1);
    }
    void drag(float, float y, float w, float h, bool fine) override {
        if (!dragging_) return;
        value_ = std::clamp(value_ + (from_ - y) / (220.0 * Layout(w, h).u) * (fine ? 0.2 : 1.0), 0.0, 1.0);
        from_ = y;
        effect_.performEdit(kAmount, value_);
    }
    void release() override {
        if (dragging_) effect_.endEdit(kAmount);
        dragging_ = false;
    }
    void doubleClick(float x, float y, float w, float h) override {
        if (Layout(w, h).onKnob(x, y)) set(kAmount, effect_.info().params[kAmount].initial);
    }
    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        if (Layout(w, h).onKnob(x, y)) set(kAmount, std::clamp(effect_.value(kAmount) + steps * (fine ? 0.01 : 0.05), 0.0, 1.0));
    }
    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (at.onKnob(x, y)) return IDC_SIZENS;
        if (inside(at.natural, x, y) || inside(at.ott, x, y) || inside(at.soft, x, y) || inside(at.at(280, 18, 60, 24), x, y))
            return IDC_HAND;
        return IDC_ARROW;
    }

private:
    void set(int id, double v) {
        effect_.beginEdit(id);
        effect_.performEdit(id, v);
        effect_.endEdit(id);
    }
    // 音の側から届いた大きさと下げた量を、すぐ上がってゆっくり戻るようにならす
    void follow() {
        const History& history = effect_.history();
        const unsigned count = history.count();
        if (count - seen_ > History::kSize / 2) seen_ = count - (std::min)(count, 4u);
        double in = 0, out = 0, down = 0;
        for (; seen_ != count; ++seen_) {
            const Frame f = history.at(seen_);
            in = (std::max)(in, static_cast<double>(f.in));
            out = (std::max)(out, static_cast<double>(f.out));
            down = (std::max)(down, -20.0 * std::log10((std::max)(f.gain, 0.001f)));
        }
        const auto level = [](double peak) { return std::clamp(1 + 20 * std::log10(peak + 1e-9) / 48, 0.0, 1.0); };
        in_ = (std::max)(level(in), in_ - 0.025);
        out_ = (std::max)(level(out), out_ - 0.025);
        down_ += (down - down_) * (down > down_ ? 0.6 : 0.18);
    }
    void drawMeter(Canvas& c, const Layout& at, float left, double value) const {
        const D2D1_RECT_F well = at.at(left, 100, 6, 190);
        c.fill(well, {0x0b0c0d}, 3 * at.u);
        const float top = well.bottom - (well.bottom - well.top) * static_cast<float>(value);
        if (value > 0.01) c.fill(D2D1::RectF(well.left, top, well.right, well.bottom), {0x9ea3a8}, 3 * at.u);
    }

    Effect& effect_;
    bool dragging_ = false;
    float from_ = 0;
    double value_ = 0, in_ = 0, out_ = 0, down_ = 0;
    unsigned seen_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<OneknobPanel>(effect); }

}  // namespace dropa::fx::oneknob
