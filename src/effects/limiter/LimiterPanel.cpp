// リミッターの画面。音の流れと下げた量を大きく見せ、天井の線はそのまま引いて動かせる
#include "LimiterPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "LimiterParams.h"

namespace dropa::fx::limiter {
namespace {

constexpr float kTopDb = 6.0f, kBottomDb = -36.0f, kReductionRange = 24.0f;  // Range はメーターの幅
constexpr unsigned kShown = 480;  // 5ms × 480 = 2.4 秒

const Color kBack{0x101116}, kCard{0x181a22}, kGrid{0xffffff, 0.06f}, kText{0xe8eaf2}, kDim{0x8a8fa3};
const Color kAccent{0x5ee6d0}, kReduce{0xff8a4c}, kTrack{0x2a2d39};

struct Layout {
    float unit, pad;
    D2D1_RECT_F graph, gr, out, truePeak, power, autoRelease;
    float knobX[3], knobY, knobRadius;
    Layout(float w, float h) {
        unit = (std::min)(w / 760.0f, h / 460.0f);
        pad = 18.0f * unit;
        const float meter = 34.0f * unit, gap = 12.0f * unit;
        const float top = h * 0.13f, bottom = h * 0.70f;
        graph = D2D1::RectF(pad, top, w - pad - meter * 2 - gap * 2, bottom);
        gr = D2D1::RectF(graph.right + gap, top + 22.0f * unit, graph.right + gap + meter, bottom - 22.0f * unit);
        out = D2D1::RectF(gr.right + gap, gr.top, gr.right + gap + meter, gr.bottom);
        const float button = 30.0f * unit, middle = h * 0.065f;
        power = D2D1::RectF(w - pad - button, middle - button / 2, w - pad, middle + button / 2);
        truePeak = D2D1::RectF(power.left - gap - button * 1.6f, power.top, power.left - gap, power.bottom);
        for (int i = 0; i < 3; ++i) knobX[i] = w * (0.22f + 0.28f * static_cast<float>(i));
        knobY = h * 0.845f;
        knobRadius = (std::min)(h * 0.068f, w * 0.06f);
        const float left = knobX[2] + knobRadius * 1.5f;
        autoRelease = D2D1::RectF(left, knobY - 12.0f * unit, left + 56.0f * unit, knobY + 12.0f * unit);
    }
};

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
float toDb(float amp) { return amp > 1e-5f ? 20.0f * std::log10(amp) : -100.0f; }
float levelY(const D2D1_RECT_F& r, float db) {
    const float t = (kTopDb - (std::max)(kBottomDb, (std::min)(kTopDb, db))) / (kTopDb - kBottomDb);
    return r.top + t * (r.bottom - r.top);
}
std::wstring number(double value, int digits, const wchar_t* unit) {
    wchar_t text[32];
    std::swprintf(text, 32, L"%.*f %ls", digits, value == 0.0 ? 0.0 : value, unit);
    return text;
}

class LimiterPanel : public Panel {
public:
    explicit LimiterPanel(Effect& effect) : effect_(effect) {}

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        const bool bypass = effect_.value(kBypass) >= 0.5;
        c.clear(kBack);
        c.text(L"LIMITER", D2D1::RectF(at.pad, 0, w * 0.5f, h * 0.13f), 22.0f * at.unit, kText, Align::Left, true);
        drawButtons(c, at, bypass);
        drawGraph(c, at, bypass);
        drawMeters(c, at);
        static const wchar_t* names[3] = {L"GAIN", L"CEILING", L"RELEASE"};
        for (int i = 0; i < 3; ++i) drawKnob(c, at, i, names[i], h, bypass);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (inside(at.power, x, y)) return toggle(kBypass);
        if (inside(at.truePeak, x, y)) return toggle(kTruePeak);
        if (inside(at.autoRelease, x, y)) return toggle(kAutoRelease);
        const int id = hit(at, x, y);
        if (id < 0) return;
        if (id == kRelease) manualRelease();  // つまみを触ったら手動に戻る
        active_ = id;
        lastY_ = y;
        effect_.beginEdit(id);
    }

    void drag(float, float y, float w, float h, bool fine) override {
        if (active_ < 0) return;
        const Layout at(w, h);
        // つまみは上へ引くと増える。天井の線は、指した高さのとおりに動く
        const float span = active_ == kCeiling && onGraph_
                               ? (at.graph.bottom - at.graph.top) * 24.0f / (kTopDb - kBottomDb)
                               : h * 0.5f;
        const double step = (lastY_ - y) / span * (fine ? 0.2 : 1.0);
        lastY_ = y;
        effect_.performEdit(active_, effect_.value(active_) + step);
    }

    void release() override {
        if (active_ >= 0) effect_.endEdit(active_);
        active_ = -1;
    }

    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        const int id = hit(at, x, y);
        if (id < 0) return press(x, y, w, h);
        release();
        set(id, effect_.info().params[id].initial);
    }

    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        const int id = hit(at, x, y);
        if (id < 0 || active_ >= 0) return;
        if (id == kRelease) manualRelease();
        // ゲインと天井は 1 目盛りで 0.5dB(Shift で 0.1dB)
        const double step = id == kRelease ? (fine ? 0.005 : 0.025) : (fine ? 0.1 : 0.5) / 24.0;
        set(id, effect_.value(id) + step * steps);
    }

    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (inside(at.power, x, y) || inside(at.truePeak, x, y) || inside(at.autoRelease, x, y)) return IDC_HAND;
        return knobAt(at, x, y) >= 0 || inside(at.graph, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    int knobAt(const Layout& at, float x, float y) const {
        for (int i = 0; i < 3; ++i)
            if (std::hypot(x - at.knobX[i], y - at.knobY) <= at.knobRadius * 1.5f) return i;  // kGain, kCeiling, kRelease の順
        return -1;
    }
    int hit(const Layout& at, float x, float y) {
        onGraph_ = inside(at.graph, x, y);
        return onGraph_ ? static_cast<int>(kCeiling) : knobAt(at, x, y);
    }
    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }
    void manualRelease() {
        if (effect_.value(kAutoRelease) >= 0.5) set(kAutoRelease, 0.0);
    }
    void toggle(int id) { set(id, effect_.value(id) >= 0.5 ? 0.0 : 1.0); }

    void drawButtons(Canvas& c, const Layout& at, bool bypass) {
        const bool truePeak = effect_.value(kTruePeak) >= 0.5;
        const float radius = (at.truePeak.bottom - at.truePeak.top) / 2;
        c.fill(at.truePeak, truePeak ? Color{kAccent.rgb, 0.18f} : kCard, radius);
        c.text(L"TP", at.truePeak, 13.0f * at.unit, truePeak ? kAccent : kDim, Align::Center, true);
        const bool automatic = effect_.value(kAutoRelease) >= 0.5;
        const float round = (at.autoRelease.bottom - at.autoRelease.top) / 2;
        c.fill(at.autoRelease, automatic ? Color{kAccent.rgb, 0.18f} : kCard, round);
        c.text(L"AUTO", at.autoRelease, 11.0f * at.unit, automatic ? kAccent : kDim, Align::Center, true);

        const float x = (at.power.left + at.power.right) / 2, y = (at.power.top + at.power.bottom) / 2;
        c.circle(x, y, radius, bypass ? kCard : Color{kAccent.rgb, 0.18f});
        const Color icon = bypass ? kDim : kAccent;
        c.arc(x, y, radius * 0.48f, -55.0f, 235.0f, icon, 2.0f * at.unit);
        c.line(x, y - radius * 0.62f, x, y - radius * 0.1f, icon, 2.0f * at.unit);
    }

    void drawGraph(Canvas& c, const Layout& at, bool bypass) {
        const D2D1_RECT_F& r = at.graph;
        c.gradient(r, Color{0x1c1f29}, Color{0x14161d}, 10.0f * at.unit);
        for (int db = 0; db >= -30; db -= 6) {
            const float y = levelY(r, static_cast<float>(db));
            c.line(r.left + 8 * at.unit, y, r.right - 8 * at.unit, y, kGrid, 1.0f);
            wchar_t label[8];
            std::swprintf(label, 8, L"%d", db);
            c.text(label, D2D1::RectF(r.left + 8 * at.unit, y - 14 * at.unit, r.left + 40 * at.unit, y), 10.0f * at.unit, kDim, Align::Left);
        }

        const unsigned count = effect_.history().count();
        const unsigned shown = (std::min)(count, kShown);
        std::vector<D2D1_POINT_2F> in, out, reduction;
        const float step = (r.right - r.left) / static_cast<float>(kShown - 1);
        for (unsigned i = 0; i < shown; ++i) {
            const Frame f = effect_.history().at(count - shown + i);
            const float x = r.right - step * static_cast<float>(shown - 1 - i);
            in.push_back(D2D1::Point2F(x, levelY(r, toDb(f.in))));
            out.push_back(D2D1::Point2F(x, levelY(r, toDb(f.out))));
            // 下げ量は目盛りと同じ幅で上から垂らし、音の形を隠しすぎないようにする
            const float down = (std::min)(kReductionRange, (std::max)(0.0f, -toDb(f.gain)));
            reduction.push_back(D2D1::Point2F(x, r.top + down / (kTopDb - kBottomDb) * (r.bottom - r.top)));
        }
        c.area(in, r.bottom, Color{0x8a8fa3, 0.20f});
        c.area(out, r.bottom, Color{kAccent.rgb, 0.28f});
        c.curve(out, kAccent, 1.5f * at.unit);
        c.area(reduction, r.top, Color{kReduce.rgb, 0.45f});
        c.curve(reduction, kReduce, 1.5f * at.unit);

        const double ceiling = ceilingDb(effect_.value(kCeiling));
        const float y = levelY(r, static_cast<float>(ceiling));
        const Color line = bypass ? kDim : kText;
        c.line(r.left, y, r.right, y, line, 1.5f * at.unit);
        const D2D1_RECT_F tag = D2D1::RectF(r.right - 74 * at.unit, y - 9 * at.unit, r.right - 4 * at.unit, y + 9 * at.unit);
        c.fill(tag, line, 9 * at.unit);
        c.text(number(ceiling, 1, L"dB").c_str(), tag, 11.0f * at.unit, kBack, Align::Center, true);
    }

    void drawMeters(Canvas& c, const Layout& at) {
        const unsigned count = effect_.history().count();
        float out = 0.0f, gain = 1.0f;
        for (unsigned i = 1; i <= (std::min)(count, 8u); ++i) {
            const Frame f = effect_.history().at(count - i);
            out = (std::max)(out, f.out);
            gain = (std::min)(gain, f.gain);
        }
        // 一番深かった下げ量は、1.5 秒残してから戻す
        const float down = (std::max)(0.0f, -toDb(gain));
        const ULONGLONG now = GetTickCount64();
        if (down >= held_ || now - heldAt_ > 1500) {
            held_ = down;
            heldAt_ = now;
        }
        const float radius = 5.0f * at.unit;
        c.fill(at.gr, kTrack, radius);
        c.fill(at.out, kTrack, radius);
        if (down > 0.05f) {
            D2D1_RECT_F bar = at.gr;
            bar.bottom = bar.top + (std::min)(1.0f, down / kReductionRange) * (at.gr.bottom - at.gr.top);
            c.fill(bar, kReduce, radius);
        }
        if (toDb(out) > kBottomDb) {
            D2D1_RECT_F bar = at.out;
            bar.top = levelY(at.out, toDb(out));
            c.fill(bar, kAccent, radius);
        }
        const float text = 11.0f * at.unit, wide = 8.0f * at.unit, tall = 20.0f * at.unit;
        const auto above = [&](const D2D1_RECT_F& r) { return D2D1::RectF(r.left - wide, r.top - tall, r.right + wide, r.top - 2); };
        const auto below = [&](const D2D1_RECT_F& r) { return D2D1::RectF(r.left - wide, r.bottom + 2, r.right + wide, r.bottom + tall); };
        c.text(L"GR", above(at.gr), text, kDim, Align::Center, true);
        c.text(L"OUT", above(at.out), text, kDim, Align::Center, true);
        wchar_t value[16];
        std::swprintf(value, 16, L"%.1f", held_ > 0.05f ? -held_ : 0.0f);
        c.text(value, below(at.gr), text, kReduce);
        if (toDb(out) > -60.0f) std::swprintf(value, 16, L"%.1f", toDb(out));
        else std::swprintf(value, 16, L"-");
        c.text(value, below(at.out), text, kText);
    }

    void drawKnob(Canvas& c, const Layout& at, int id, const wchar_t* name, float h, bool bypass) {
        const float x = at.knobX[id], y = at.knobY, r = at.knobRadius;
        const float v = static_cast<float>(effect_.value(id));
        // 自動の時の Release は使われないので、沈めて値を出さない
        const bool idle = id == kRelease && effect_.value(kAutoRelease) >= 0.5;
        const Color color = bypass || idle ? kDim : kAccent;
        c.circle(x, y, r * 0.82f, active_ == id ? Color{0x2c303d} : Color{0x222531});
        c.arc(x, y, r * 1.1f, 135.0f, 405.0f, kTrack, 4.0f * at.unit);
        c.arc(x, y, r * 1.1f, 135.0f, 135.0f + 270.0f * v, color, 4.0f * at.unit);
        const float a = (135.0f + 270.0f * v) * 3.14159265f / 180.0f;
        c.line(x + std::cos(a) * r * 0.35f, y + std::sin(a) * r * 0.35f, x + std::cos(a) * r * 0.7f, y + std::sin(a) * r * 0.7f,
               kText, 3.0f * at.unit);
        const float wide = 80.0f * at.unit, half = 10.0f * at.unit;
        c.text(name, D2D1::RectF(x - wide, h * 0.74f - half, x + wide, h * 0.74f + half), 11.0f * at.unit, kDim, Align::Center, true);
        const double plain = effect_.info().params[id].plain(v);
        const std::wstring value = id == kRelease ? number(plain, 0, L"ms") : number(plain, 1, L"dB");
        c.text(idle ? L"AUTO" : value.c_str(), D2D1::RectF(x - wide, h * 0.952f - half, x + wide, h * 0.952f + half), 13.0f * at.unit, kText);
    }

    Effect& effect_;
    int active_ = -1;
    bool onGraph_ = false;
    float lastY_ = 0.0f, held_ = 0.0f;
    ULONGLONG heldAt_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<LimiterPanel>(effect); }

}  // namespace dropa::fx::limiter
