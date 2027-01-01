// リミッターの画面。音の流れと下げた量を大きく見せ、天井の線はそのまま引いて動かせる
#include "LimiterPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "LimiterParams.h"
#include "Logo.h"

namespace dropa::fx::limiter {
namespace {

constexpr float kTopDb = 6.0f, kBottomDb = -36.0f, kReductionRange = 24.0f;  // Range はメーターの幅
constexpr unsigned kPoints = 240, kPerPoint = 2;  // 1点が 10ms、全体で 2.4 秒

// Dropa 本体(ui/studio.css)と同じ色。光らせない
const Color kBack{0x141518}, kWell{0x0e0f12}, kCard{0x1b1d21}, kOn{0x2b2e34}, kText{0xd9dce1}, kDim{0x7d828b};
const Color kSignal{0x6fb7d6}, kReduce{0xe5484d}, kTrack{0x23252a};
const Color kScreen{0x090a0c}, kGrid{0x2b2e34};

struct Layout {
    float unit, pad;
    D2D1_RECT_F graph, gr, out, truePeak, oversampling, power, autoRelease, loudness[3], restart, over;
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
        oversampling = D2D1::RectF(truePeak.left - gap - button * 1.6f, power.top, truePeak.left - gap, power.bottom);
        // ロゴと右のボタンの間に、LUFS の3つの値と測り直しのボタン
        const float left3 = pad + 222.0f * unit, cell = 88.0f * unit;
        for (int i = 0; i < 3; ++i)
            loudness[i] = D2D1::RectF(left3 + cell * i, middle - 20.0f * unit, left3 + cell * (i + 1), middle + 20.0f * unit);
        restart = D2D1::RectF(loudness[2].right + 2 * unit, middle - 12.0f * unit, loudness[2].right + 26 * unit, middle + 12.0f * unit);
        over = D2D1::RectF(restart.right + 8 * unit, middle - 18.0f * unit, restart.right + 48 * unit, middle + 18.0f * unit);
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
        drawLogo(c, at.pad, h * 0.065f - 12.0f * at.unit * 1.1f, 1.1f * at.unit);
        drawButtons(c, at, bypass);
        drawLoudness(c, at);
        drawOver(c, at);
        drawGraph(c, at, bypass);
        drawMeters(c, at);
        static const wchar_t* names[3] = {L"THRESHOLD", L"CEILING", L"RELEASE"};
        for (int i = 0; i < 3; ++i) drawKnob(c, at, i, names[i], h, bypass);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (inside(at.power, x, y)) return toggle(kBypass);
        if (inside(at.restart, x, y)) return effect_.history().requestRestart();
        if (inside(at.truePeak, x, y)) return toggle(kTruePeak);
        if (inside(at.autoRelease, x, y)) return toggle(kAutoRelease);
        if (inside(at.oversampling, x, y)) return nextOversampling(oversamplingChoice(effect_.value(kOversampling)) == 5 ? -5 : 1);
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
        if (inside(at.oversampling, x, y)) return nextOversampling(steps > 0 ? 1 : -1);
        const int id = hit(at, x, y);
        if (id < 0 || active_ >= 0) return;
        if (id == kRelease) manualRelease();
        // しきい値と天井は 1 目盛りで 0.5dB(Shift で 0.1dB)
        const double step = id == kRelease ? (fine ? 0.005 : 0.025) : (fine ? 0.1 : 0.5) / 24.0;
        set(id, effect_.value(id) + step * steps);
    }

    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (inside(at.power, x, y) || inside(at.truePeak, x, y) || inside(at.autoRelease, x, y) || inside(at.oversampling, x, y) ||
            inside(at.restart, x, y))
            return IDC_HAND;
        return knobAt(at, x, y) >= 0 || inside(at.graph, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    int knobAt(const Layout& at, float x, float y) const {
        for (int i = 0; i < 3; ++i)
            if (std::hypot(x - at.knobX[i], y - at.knobY) <= at.knobRadius * 1.5f) return i;  // kThreshold, kCeiling, kRelease の順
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
    void nextOversampling(int by) {
        const int choice = (std::max)(0, (std::min)(5, oversamplingChoice(effect_.value(kOversampling)) + by));
        set(kOversampling, choice / 5.0);
    }
    void manualRelease() {
        if (effect_.value(kAutoRelease) >= 0.5) set(kAutoRelease, 0.0);
    }
    void toggle(int id) { set(id, effect_.value(id) >= 0.5 ? 0.0 : 1.0); }

    void drawButtons(Canvas& c, const Layout& at, bool bypass) {
        const bool truePeak = effect_.value(kTruePeak) >= 0.5;
        const float radius = (at.truePeak.bottom - at.truePeak.top) / 2;
        c.fill(at.truePeak, truePeak ? kOn : kCard, radius);
        c.text(L"TP", at.truePeak, 13.0f * at.unit, truePeak ? kText : kDim, Align::Center, true);
        const double value = effect_.value(kOversampling);
        const bool over = oversamplingChoice(value) > 0;
        c.fill(at.oversampling, over ? kOn : kCard, radius);
        const std::wstring times = over ? std::to_wstring(static_cast<int>(oversamplingTimes(value))) + L"\u00d7" : L"OS";
        c.text(times.c_str(), at.oversampling, 13.0f * at.unit, over ? kText : kDim, Align::Center, true);
        const bool automatic = effect_.value(kAutoRelease) >= 0.5;
        const float round = (at.autoRelease.bottom - at.autoRelease.top) / 2;
        c.fill(at.autoRelease, automatic ? kOn : kCard, round);
        c.text(L"AUTO", at.autoRelease, 11.0f * at.unit, automatic ? kText : kDim, Align::Center, true);

        const float x = (at.power.left + at.power.right) / 2, y = (at.power.top + at.power.bottom) / 2;
        c.circle(x, y, radius, bypass ? kCard : kOn);
        const Color icon = bypass ? kDim : kText;
        c.arc(x, y, radius * 0.48f, -55.0f, 235.0f, icon, 2.0f * at.unit);
        c.line(x, y - radius * 0.62f, x, y - radius * 0.1f, icon, 2.0f * at.unit);
    }

    // 超えたら 3 秒点くランプ
    void drawOver(Canvas& c, const Layout& at) {
        const unsigned overs = effect_.history().overs();
        const ULONGLONG now = GetTickCount64();
        if (overs != overs_) {
            overs_ = overs;
            overAt_ = now;
        }
        const bool lit = overAt_ != 0 && now - overAt_ < 3000;
        const float u = at.unit, x = (at.over.left + at.over.right) / 2, y = at.over.top + 12 * u;
        if (lit) c.circle(x, y, 10 * u, Color{kReduce.rgb, 0.3f});
        c.circle(x, y, 6.5f * u, lit ? kReduce : kTrack);
        c.text(L"OVER", D2D1::RectF(at.over.left, at.over.bottom - 12 * u, at.over.right, at.over.bottom), 8.5f * u, lit ? kReduce : kDim,
               Align::Center, true);
    }

    void drawLoudness(Canvas& c, const Layout& at) {
        const Loudness now = effect_.history().loudness();
        const float values[3] = {now.momentary, now.shortTerm, now.integrated};
        static const wchar_t* names[3] = {L"MOMENTARY", L"SHORT TERM", L"INTEGRATED"};
        const float u = at.unit;
        for (int i = 0; i < 3; ++i) {
            const D2D1_RECT_F& r = at.loudness[i];
            c.fill(D2D1::RectF(r.left + 2 * u, r.top, r.right - 2 * u, r.bottom), i == 2 ? kCard : kWell, 4 * u);
            c.text(names[i], D2D1::RectF(r.left, r.top + 3 * u, r.right, r.top + 15 * u), 8.5f * u, kDim, Align::Center, true);
            wchar_t value[16];
            if (values[i] > -99.0f) std::swprintf(value, 16, L"%.1f", values[i]);
            else std::swprintf(value, 16, L"-");
            c.text(value, D2D1::RectF(r.left, r.top + 15 * u, r.right, r.bottom - 2 * u), 17.0f * u, i == 2 ? kSignal : kText, Align::Center,
                   true);
        }
        // 全体の値の測り直し。一周する矢印
        const float x = (at.restart.left + at.restart.right) / 2, y = (at.restart.top + at.restart.bottom) / 2, radius = 6.5f * u;
        c.arc(x, y, radius, -30.0f, 250.0f, kDim, 1.8f * u);
        const float a = 250.0f * 3.14159265f / 180.0f, tipX = x + std::cos(a) * radius, tipY = y + std::sin(a) * radius;
        c.line(tipX, tipY, tipX - 4.5f * u, tipY - 0.5f * u, kDim, 1.8f * u);
        c.line(tipX, tipY, tipX - 1.0f * u, tipY + 4.0f * u, kDim, 1.8f * u);
    }

    // 音を映すモニター。枠の中の画面に目盛りを引き、波を左へ流す
    void drawGraph(Canvas& c, const Layout& at, bool bypass) {
        const D2D1_RECT_F& r = at.graph;
        const float u = at.unit;
        const D2D1_RECT_F screen = D2D1::RectF(r.left + 6 * u, r.top + 6 * u, r.right - 6 * u, r.bottom - 6 * u);
        c.fill(r, kCard, 6 * u);
        c.fill(screen, kScreen, 2 * u);
        c.stroke(screen, kGrid, 1.0f * u, 2 * u);

        const unsigned count = effect_.history().count();
        const unsigned end = count - count % kPerPoint;  // 区切りを固定して、波がちらつかないようにする
        const float left = screen.left + 1 * u, base = screen.bottom - 1 * u;
        const float step = (screen.right - screen.left - 2 * u) / static_cast<float>(kPoints - 1);
        const auto clamped = [&](float amp) { return (std::max)(screen.top + 1 * u, (std::min)(base, levelY(r, toDb(amp)))); };
        std::vector<D2D1_POINT_2F> before, after;
        for (unsigned point = 0; point < kPoints; ++point) {
            const unsigned back = (kPoints - point) * kPerPoint;
            float in = 0.0f, out = 0.0f;
            if (back <= end)
                for (unsigned i = 0; i < kPerPoint; ++i) {
                    const Frame f = effect_.history().at(end - back + i);
                    in = (std::max)(in, f.in);
                    out = (std::max)(out, f.out);
                }
            const float x = left + step * static_cast<float>(point);
            const float kept = clamped(out);
            before.push_back(D2D1::Point2F(x, (std::min)(kept, clamped(in))));
            after.push_back(D2D1::Point2F(x, kept));
        }
        // 先に入った音を赤で塗り、出ていく音を青で重ねる。はみ出て残る赤が削られた分
        c.area(before, base, Color{kReduce.rgb, 0.75f});
        c.area(after, base, kScreen);
        c.area(after, base, Color{kSignal.rgb, 0.45f});
        c.curve(after, kSignal, 1.5f * u);

        // 目盛りは波の上に重ねる
        for (int db = 0; db >= -30; db -= 6) {
            const float line = levelY(r, static_cast<float>(db));
            c.line(screen.left, line, screen.right, line, Color{kDim.rgb, 0.22f}, 1.0f);
            c.text(std::to_wstring(db).c_str(), D2D1::RectF(screen.left + 4 * u, line - 12 * u, screen.left + 28 * u, line), 9.0f * u,
                   kDim, Align::Left);
        }
        for (int i = 1; i < 12; ++i) {
            const float x = screen.left + (screen.right - screen.left) * static_cast<float>(i) / 12.0f;
            c.line(x, screen.top, x, screen.bottom, Color{kDim.rgb, 0.12f}, 1.0f);
        }

        const double ceiling = ceilingDb(effect_.value(kCeiling));
        const float y = levelY(r, static_cast<float>(ceiling));
        const Color line = bypass ? kDim : kText;
        c.line(screen.left, y, screen.right, y, line, 1.5f * u);
        const D2D1_RECT_F tag = D2D1::RectF(screen.right - 72 * u, y - 10 * u, screen.right - 4 * u, y + 10 * u);
        c.fill(tag, line, 3 * u);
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
            c.fill(cell(at.out), 1.0f - t < level ? kSignal : kTrack, 2 * at.unit);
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
        const Color color = bypass || idle ? kDim : kText;
        c.circle(x, y, r * 0.86f, kWell);
        c.circle(x, y, r * 0.8f, active_ == id ? kCard : Color{0x1f2126});
        const float to = 135.0f + 270.0f * v;
        c.arc(x, y, r * 1.1f, 135.0f, 405.0f, kTrack, 2.5f * at.unit);
        c.arc(x, y, r * 1.1f, 135.0f, to, bypass || idle ? kDim : kSignal, 3.0f * at.unit);
        const float a = to * 3.14159265f / 180.0f;
        c.line(x + std::cos(a) * r * 0.3f, y + std::sin(a) * r * 0.3f, x + std::cos(a) * r * 0.68f, y + std::sin(a) * r * 0.68f,
               color, 2.5f * at.unit);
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
    ULONGLONG heldAt_ = 0, overAt_ = 0;
    unsigned overs_ = effect_.history().overs();
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<LimiterPanel>(effect); }

}  // namespace dropa::fx::limiter
