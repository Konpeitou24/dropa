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
constexpr unsigned kBars = 96, kPerBar = 5;  // 棒1本が 25ms、全体で 2.4 秒
constexpr float kWaveScale = 0.84f;          // 波形が使う高さ(上は下げ量の場所)

const Color kBack{0x07080d}, kCard{0x161926}, kGrid{0xffffff, 0.05f}, kText{0xeef1ff}, kDim{0x737a99};
const Color kAccent{0x46f0e0}, kViolet{0x8b6cff}, kReduce{0xff5f7e}, kTrack{0x1d2030};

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
// 波形の中心から、その大きさまでの長さ
float waveHeight(const D2D1_RECT_F& r, float db) {
    const float t = ((std::min)(kTopDb, db) - kBottomDb) / (kTopDb - kBottomDb);
    return (std::max)(0.0f, t) * (r.bottom - r.top) * 0.5f * kWaveScale;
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
        c.gradient(D2D1::RectF(0, 0, w, h), Color{0x161a2c}, kBack);
        c.fill(D2D1::RectF(at.pad, h * 0.043f, at.pad + 4 * at.unit, h * 0.087f), bypass ? kDim : kAccent, 2 * at.unit);
        c.text(L"LIMITER", D2D1::RectF(at.pad + 14 * at.unit, 0, w * 0.5f, h * 0.13f), 22.0f * at.unit, kText, Align::Left, true);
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
        // 下側の天井の線は、上下が逆に映っている
        direction_ = onGraph_ && y > (at.graph.top + at.graph.bottom) / 2 ? -1.0f : 1.0f;
        effect_.beginEdit(id);
    }

    void drag(float, float y, float w, float h, bool fine) override {
        if (active_ < 0) return;
        const Layout at(w, h);
        // つまみは上へ引くと増える。天井の線は、指した高さのとおりに動く
        const bool onLine = active_ == kCeiling && onGraph_;
        const float span = onLine ? waveHeight(at.graph, kTopDb) * 24.0f / (kTopDb - kBottomDb) : h * 0.5f;
        const double step = (lastY_ - y) / span * (fine ? 0.2 : 1.0) * (onLine ? direction_ : 1.0f);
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
        const float u = at.unit, middle = (r.top + r.bottom) / 2;
        c.gradient(r, Color{0x0d0f19}, Color{0x0a0b12}, 14 * u);
        c.stroke(r, Color{0x8b6cff, 0.22f}, 1.0f, 14 * u);
        for (int i = 1; i < 12; ++i) {
            const float x = r.left + (r.right - r.left) * static_cast<float>(i) / 12.0f;
            c.line(x, r.top + 6 * u, x, r.bottom - 6 * u, kGrid, 1.0f);
        }
        c.line(r.left + 8 * u, middle, r.right - 8 * u, middle, Color{0x46f0e0, 0.25f}, 1.0f);

        const double ceiling = ceilingDb(effect_.value(kCeiling));
        const float limit = waveHeight(r, static_cast<float>(ceiling));
        const unsigned count = effect_.history().count();
        const unsigned end = count - count % kPerBar;  // 区切りを固定して、棒がちらつかないようにする
        const float step = (r.right - r.left - 16 * u) / static_cast<float>(kBars);
        const float width = step * 0.62f;
        for (unsigned bar = 0; bar < kBars; ++bar) {
            const unsigned back = (kBars - bar) * kPerBar;
            if (back > end) continue;
            float in = 0.0f, out = 0.0f, gain = 1.0f;
            for (unsigned i = 0; i < kPerBar; ++i) {
                const Frame f = effect_.history().at(end - back + i);
                in = (std::max)(in, f.in);
                out = (std::max)(out, f.out);
                gain = (std::min)(gain, f.gain);
            }
            const float x = r.left + 8 * u + step * static_cast<float>(bar);
            // 古いほど薄くして、流れていく感じを出す
            const float fade = 0.3f + 0.7f * static_cast<float>(bar) / static_cast<float>(kBars - 1);
            const auto capsule = [&](float top, float bottom) { return D2D1::RectF(x, top, x + width, bottom); };
            const float inside = waveHeight(r, toDb(out)), outside = waveHeight(r, toDb(in));
            if (outside > inside + 1.0f)  // 削られた分
                c.fill(capsule(middle - outside, middle + outside), Color{kReduce.rgb, 0.38f * fade}, width / 2);
            if (inside > 0.5f) {
                const Color tip{kViolet.rgb, fade}, core{kAccent.rgb, fade};
                c.fill(D2D1::RectF(x - width * 0.3f, middle - inside, x + width * 1.3f, middle + inside),
                       Color{kAccent.rgb, 0.07f * fade}, width * 0.8f);  // にじむ光
                c.gradient(capsule(middle - inside, middle), tip, core);
                c.gradient(capsule(middle, middle + inside), core, tip);
            }
            const float down = (std::min)(kReductionRange, (std::max)(0.0f, -toDb(gain)));
            if (down > 0.1f)
                c.gradient(capsule(r.top, r.top + down / kReductionRange * (r.bottom - r.top) * 0.2f),
                           Color{kReduce.rgb, fade}, Color{0xffb15c, fade}, width / 2);
        }

        const Color line = bypass ? kDim : kText;
        for (float y : {middle - limit, middle + limit}) {
            c.line(r.left, y, r.right, y, Color{line.rgb, 0.12f}, 7 * u);
            c.line(r.left, y, r.right, y, Color{line.rgb, 0.85f}, 1.2f * u);
        }
        const float y = middle - limit;
        const D2D1_RECT_F tag = D2D1::RectF(r.right - 76 * u, y - 10 * u, r.right - 6 * u, y + 10 * u);
        c.fill(tag, line, 10 * u);
        c.text(number(ceiling, 1, L"dB").c_str(), tag, 11.0f * u, kBack, Align::Center, true);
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
        // 光る目盛りを積んだメーター。下げ量は上から、出力は下から点く
        const float reduced = (std::min)(1.0f, down / kReductionRange);
        const float level = (std::max)(0.0f, ((std::min)(kTopDb, toDb(out)) - kBottomDb) / (kTopDb - kBottomDb));
        constexpr int kSegments = 28;
        const float pitch = (at.gr.bottom - at.gr.top) / kSegments;
        for (int i = 0; i < kSegments; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / kSegments;  // 上から 0〜1
            const float y = at.gr.top + pitch * static_cast<float>(i);
            const auto cell = [&](const D2D1_RECT_F& r) { return D2D1::RectF(r.left + 4 * at.unit, y, r.right - 4 * at.unit, y + pitch * 0.66f); };
            c.fill(cell(at.gr), t < reduced ? kReduce : kTrack, 2 * at.unit);
            c.fill(cell(at.out), 1.0f - t < level ? (t < 0.25f ? kViolet : kAccent) : kTrack, 2 * at.unit);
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
        const float body = r * 0.84f;
        c.gradient(D2D1::RectF(x - body, y - body, x + body, y + body), active_ == id ? Color{0x3b4160} : Color{0x2b3048},
                   Color{0x11131e}, body);
        c.arc(x, y, r * 1.1f, 135.0f, 405.0f, kTrack, 4.0f * at.unit);
        const float to = 135.0f + 270.0f * v;
        c.arc(x, y, r * 1.1f, 135.0f, to, Color{color.rgb, 0.12f}, 12.0f * at.unit);  // にじむ光
        c.arc(x, y, r * 1.1f, 135.0f, to, Color{color.rgb, 0.25f}, 7.0f * at.unit);
        c.arc(x, y, r * 1.1f, 135.0f, to, color, 3.0f * at.unit);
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
    float lastY_ = 0.0f, held_ = 0.0f, direction_ = 1.0f;
    ULONGLONG heldAt_ = 0;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<LimiterPanel>(effect); }

}  // namespace dropa::fx::limiter
