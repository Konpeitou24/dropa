// EQ の画面。グラフの好きな所を押すと点が増え、引くと周波数と量、ホイールで幅が変わる
#include "EqPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "EqFilter.h"
#include "Logo.h"
#include "Spectrum.h"

namespace dropa::fx::eq {
namespace {

constexpr float kRange = 24.0f;  // グラフの上下の dB

const Color kBack{0x141518}, kWell{0x0e0f12}, kCard{0x1b1d21}, kPressed{0x2b2e34}, kText{0xd9dce1}, kDim{0x7d828b};
const Color kSignal{0x6fb7d6}, kTrack{0x23252a}, kScreen{0x090a0c}, kGrid{0x2b2e34};
const Color kBandColors[8] = {{0x6fb7d6}, {0xe5a85a}, {0x8fd08a}, {0xd98ac4}, {0xe5d36a}, {0x9a95e0}, {0xe5787c}, {0x6fd0bd}};

Color bandColor(int band, float alpha = 1.0f) { return {kBandColors[band % 8].rgb, alpha}; }
bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
bool usesGain(int type) { return type == kBell || type == kLowShelf || type == kHighShelf; }

struct Layout {
    float unit;
    D2D1_RECT_F graph, power, channels[kChannels], remove;
    float knobX[4], knobY, knobRadius;  // 周波数、量、幅、出力
    Layout(float w, float h) {
        unit = (std::min)(w / 860.0f, h / 520.0f);
        const float u = unit, pad = 16 * u, button = 30 * u;
        power = D2D1::RectF(w - pad - button, 14 * u, w - pad, 14 * u + button);
        graph = D2D1::RectF(pad, 58 * u, w - pad, h - 112 * u);
        const float top = graph.bottom + 16 * u, cell = 40 * u;
        for (int i = 0; i < kChannels; ++i)
            channels[i] = D2D1::RectF(pad + cell * 1.2f * i, top + 24 * u, pad + cell * 1.2f * i + 45 * u, top + 52 * u);
        const float from = pad + 300 * u, to = w - 210 * u, step = (to - from) / 2;
        for (int i = 0; i < 3; ++i) knobX[i] = from + step * i;
        knobX[3] = w - 64 * u;
        knobY = graph.bottom + 54 * u;
        knobRadius = 21 * u;
        remove = D2D1::RectF(to + 56 * u, knobY - 17 * u, to + 90 * u, knobY + 17 * u);
    }
    // 右クリックで出す形の一覧。押した所のそばに、グラフからはみ出さないように置く
    D2D1_RECT_F choices(float px, float py) const {
        const float w = (40 * kTypes + 8) * unit, h = 42 * unit, gap = 16 * unit;
        const D2D1_RECT_F s = screen();
        const float left = (std::max)(s.left, (std::min)(s.right - w, px - w / 2));
        const float top = py - gap - h >= s.top ? py - gap - h : py + gap;
        return D2D1::RectF(left, top, left + w, top + h);
    }
    D2D1_RECT_F choice(const D2D1_RECT_F& box, int i) const {
        const float left = box.left + (6 + 40 * i) * unit;
        return D2D1::RectF(left, box.top + 4 * unit, left + 36 * unit, box.bottom - 4 * unit);
    }
    // グラフの内側と、値との変換
    D2D1_RECT_F screen() const { return D2D1::RectF(graph.left + 5 * unit, graph.top + 5 * unit, graph.right - 5 * unit, graph.bottom - 5 * unit); }
    float x(double hz) const { return screen().left + static_cast<float>(freqValue(hz)) * (screen().right - screen().left); }
    double hz(float px) const {
        const double t = (px - screen().left) / (screen().right - screen().left);
        return freqHz((std::max)(0.0, (std::min)(1.0, t)));
    }
    float y(double db) const {
        const D2D1_RECT_F s = screen();
        return (s.top + s.bottom) / 2 - static_cast<float>(db) / kRange * (s.bottom - s.top) / 2;
    }
    double db(float py) const {
        const D2D1_RECT_F s = screen();
        return (std::max)(-kRange, (std::min)(kRange, ((s.top + s.bottom) / 2 - py) / ((s.bottom - s.top) / 2) * kRange));
    }
};

class EqPanel : public Panel {
public:
    explicit EqPanel(Effect& effect) : effect_(effect) {
        for (int i = 0; i < kBands && selected_ < 0; ++i)
            if (on(i)) selected_ = i;
    }

    void draw(Canvas& c, float w, float h) override {
        const Layout at(w, h);
        if (selected_ >= 0 && !on(selected_)) selected_ = -1;  // DAW の側で消された
        c.clear(kBack);
        drawLogo(c, 18 * at.unit, 17 * at.unit, 1.1f * at.unit);
        drawPower(c, at);
        drawGraph(c, at);
        drawBar(c, at);
        drawChoices(c, at);
    }

    // 点の上なら、その点の形を変える。何もない所なら、選んだ形の点をそこに作る
    void menu(float x, float y, float w, float h) override {
        const Layout at(w, h);
        open_ = false;
        if (!inside(at.graph, x, y)) return;
        target_ = nodeAt(at, x, y);
        if (target_ >= 0) selected_ = target_;
        openX_ = x;
        openY_ = y;
        open_ = true;
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        lastX_ = x;
        lastY_ = y;
        if (open_) return pick(at, x, y);
        if (inside(at.power, x, y)) return set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
        if (const int knob = knobAt(at, x, y); knob >= 0) return hold(knobId(knob));
        if (selected_ >= 0) {
            for (int i = 0; i < kChannels; ++i)
                if (inside(at.channels[i], x, y)) return set(id(selected_, kChannel), channelValue(i));
            if (inside(at.remove, x, y)) return removeBand(selected_);
        }
        if (!inside(at.graph, x, y)) return;
        const int node = nodeAt(at, x, y);
        if (node >= 0) return grab(node);
        const int band = add(at.hz(x), at.db(y));
        if (band >= 0) grab(band);
    }

    void drag(float x, float y, float w, float h, bool fine) override {
        const Layout at(w, h);
        const float dx = x - lastX_, dy = y - lastY_;
        lastX_ = x;
        lastY_ = y;
        const double slow = fine ? 0.15 : 1.0;
        if (knob_ >= 0) return nudge(knob_, -dy / (180.0 * at.unit) * slow);
        if (node_ < 0) return;
        // 点は指に付いてくる。Shift は細かく動かす
        const D2D1_RECT_F s = at.screen();
        nudge(id(node_, kFreq), dx / (s.right - s.left) * slow);
        if (usesGain(shapeOf(node_))) nudge(id(node_, kGain), gainValue(-dy / ((s.bottom - s.top) / 2) * kRange * slow) - 0.5);
        else nudge(id(node_, kQ), -dy / (220.0 * at.unit) * slow);
    }

    void release() override {
        if (knob_ >= 0) effect_.endEdit(knob_);
        if (node_ >= 0) {
            effect_.endEdit(id(node_, kFreq));
            effect_.endEdit(id(node_, usesGain(grabbed_) ? kGain : kQ));
        }
        knob_ = node_ = -1;
    }

    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        release();
        open_ = false;
        if (const int knob = knobAt(at, x, y); knob >= 0) return set(knobId(knob), effect_.info().params[knobId(knob)].initial);
        if (inside(at.graph, x, y))
            if (const int node = nodeAt(at, x, y); node >= 0) return removeBand(node);
        press(x, y, w, h);
    }

    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        open_ = false;
        if (node_ >= 0 && usesGain(shapeOf(node_))) return nudge(id(node_, kQ), (fine ? 0.01 : 0.05) * steps);
        if (node_ >= 0 || knob_ >= 0) return;
        if (const int knob = knobAt(at, x, y); knob >= 0)
            return set(knobId(knob), effect_.value(knobId(knob)) + (fine ? 0.002 : 0.0104) * steps);
        if (!inside(at.graph, x, y)) return;
        const int node = nodeAt(at, x, y);
        if (node >= 0) selected_ = node;
        if (selected_ >= 0) set(id(selected_, kQ), effect_.value(id(selected_, kQ)) + (fine ? 0.01 : 0.05) * steps);
    }

    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (open_) return inside(at.choices(openX_, openY_), x, y) ? IDC_HAND : IDC_ARROW;
        if (inside(at.power, x, y)) return IDC_HAND;
        if (knobAt(at, x, y) >= 0) return IDC_SIZENS;
        if (selected_ >= 0) {
            for (const auto& r : at.channels)
                if (inside(r, x, y)) return IDC_HAND;
            if (inside(at.remove, x, y)) return IDC_HAND;
        }
        if (!inside(at.graph, x, y)) return IDC_ARROW;
        return nodeAt(at, x, y) >= 0 ? IDC_SIZEALL : IDC_CROSS;
    }

    // Backspace で選んでいる点を消す。Esc は一覧を閉じる
    void type(wchar_t key) override {
        if (key == 27) open_ = false;
        if (key == L'\b' && selected_ >= 0 && node_ < 0) removeBand(selected_);
    }

private:
    bool on(int band) const { return effect_.value(id(band, kOn)) >= 0.5; }
    int shapeOf(int band) const { return typeOf(effect_.value(id(band, kType))); }
    double plain(int param) const { return effect_.info().params[param].plain(effect_.value(param)); }

    // 一覧を開いている時の左クリック。外を押した時は閉じるだけ
    void pick(const Layout& at, float x, float y) {
        open_ = false;
        const D2D1_RECT_F box = at.choices(openX_, openY_);
        for (int i = 0; i < kTypes; ++i) {
            if (!inside(at.choice(box, i), x, y)) continue;
            if (target_ < 0) {
                target_ = add(at.hz(openX_), at.db(openY_));
                if (target_ < 0) return;
                selected_ = target_;
                if (i == kLowCut || i == kHighCut) set(id(target_, kQ), qValue(0.71));
            }
            if (on(target_)) set(id(target_, kType), typeValue(i));
        }
    }

    void set(int param, double value) {
        effect_.beginEdit(param);
        effect_.performEdit(param, value);
        effect_.endEdit(param);
    }
    void nudge(int param, double by) { effect_.performEdit(param, effect_.value(param) + by); }
    void hold(int param) {
        knob_ = param;
        effect_.beginEdit(param);
    }
    void grab(int band) {
        selected_ = node_ = band;
        grabbed_ = shapeOf(band);
        effect_.beginEdit(id(band, kFreq));
        effect_.beginEdit(id(band, usesGain(grabbed_) ? kGain : kQ));
    }
    // 空いているバンドを使う。全部使っていたら増やさない
    int add(double hz, double db) {
        for (int band = 0; band < kBands; ++band) {
            if (on(band)) continue;
            set(id(band, kType), typeValue(kBell));
            set(id(band, kChannel), channelValue(kStereo));
            set(id(band, kFreq), freqValue(hz));
            set(id(band, kGain), gainValue(db));
            set(id(band, kQ), qValue(1.0));
            set(id(band, kOn), 1.0);
            return band;
        }
        return -1;
    }
    void removeBand(int band) {
        set(id(band, kOn), 0.0);
        if (selected_ == band) selected_ = -1;
    }

    // 点の位置。量を持たない形は 0dB の線に置く
    D2D1_POINT_2F node(const Layout& at, int band) const {
        return D2D1::Point2F(at.x(plain(id(band, kFreq))), at.y(usesGain(shapeOf(band)) ? plain(id(band, kGain)) : 0.0));
    }
    int nodeAt(const Layout& at, float x, float y) const {
        int found = -1;
        float nearest = 13.0f * at.unit;
        for (int i = 0; i < kBands; ++i) {
            if (!on(i)) continue;
            const D2D1_POINT_2F p = node(at, i);
            const float away = std::hypot(x - p.x, y - p.y) - (i == selected_ ? 0.5f : 0.0f);
            if (away <= nearest) {
                nearest = away;
                found = i;
            }
        }
        return found;
    }
    int knobId(int knob) const { return knob == 3 ? static_cast<int>(kOutput) : id(selected_, kFreq + knob); }
    int knobAt(const Layout& at, float x, float y) const {
        for (int i = 0; i < 4; ++i)
            if ((i == 3 || selected_ >= 0) && std::hypot(x - at.knobX[i], y - at.knobY) <= at.knobRadius * 1.4f) return i;
        return -1;
    }

    void drawPower(Canvas& c, const Layout& at) {
        const bool bypass = effect_.value(kBypass) >= 0.5;
        const float radius = (at.power.bottom - at.power.top) / 2, x = at.power.left + radius, y = at.power.top + radius;
        c.circle(x, y, radius, bypass ? kCard : kPressed);
        const Color color = bypass ? kDim : kText;
        c.arc(x, y, radius * 0.48f, -55.0f, 235.0f, color, 2.0f * at.unit);
        c.line(x, y - radius * 0.62f, x, y - radius * 0.1f, color, 2.0f * at.unit);
    }

    void drawGraph(Canvas& c, const Layout& at) {
        const float u = at.unit;
        const D2D1_RECT_F s = at.screen();
        const bool bypass = effect_.value(kBypass) >= 0.5;
        c.fill(at.graph, kCard, 6 * u);
        c.fill(s, kScreen, 2 * u);
        const Scope& scope = effect_.history().scope;
        const double rate = scope.sampleRate.load();

        // 後ろに出ていく音の分布。高い音ほど小さく見えるので、少し傾けて描く
        spectrum_.update(scope);
        constexpr int kPoints = 220;
        std::vector<D2D1_POINT_2F> points;
        for (int i = 0; i <= kPoints; ++i) {
            const double t = static_cast<double>(i) / kPoints, half = 0.5 / kPoints;
            const float raw = spectrum_.level(freqHz(t - half), freqHz(t + half), rate);
            // 無音は傾けても底のままにする
            const float level = raw < -90.0f ? -200.0f : raw + static_cast<float>(4.5 * std::log2(freqHz(t) / 1000.0));
            const float part = (std::max)(0.0f, (std::min)(1.0f, (level + 84.0f) / 84.0f));
            points.push_back(D2D1::Point2F(s.left + static_cast<float>(t) * (s.right - s.left), s.bottom - part * (s.bottom - s.top)));
        }
        c.area(points, s.bottom, Color{kSignal.rgb, 0.16f});
        c.curve(points, Color{kSignal.rgb, 0.45f}, 1.0f * u);

        static const std::pair<double, const wchar_t*> marks[] = {{50, L"50"}, {100, L"100"}, {200, L"200"}, {500, L"500"},
                                                                  {1000, L"1k"}, {2000, L"2k"}, {5000, L"5k"}, {10000, L"10k"}};
        for (const auto& [hz, name] : marks) {
            const float x = at.x(hz);
            c.line(x, s.top, x, s.bottom, Color{kDim.rgb, 0.14f}, 1.0f);
            c.text(name, D2D1::RectF(x - 20 * u, s.bottom - 14 * u, x + 20 * u, s.bottom - 1 * u), 9.0f * u, kDim);
        }
        for (int db = -18; db <= 18; db += 6) {
            const float y = at.y(db);
            c.line(s.left, y, s.right, y, Color{kDim.rgb, db == 0 ? 0.45f : 0.14f}, 1.0f);
            const std::wstring name = (db > 0 ? L"+" : L"") + std::to_wstring(db);
            c.text(name.c_str(), D2D1::RectF(s.right - 30 * u, y - 12 * u, s.right - 4 * u, y), 9.0f * u, kDim, Align::Right);
        }

        // 掛かっている全部を足した線と、選んでいるバンドだけの形
        std::vector<Coefficients> all;
        for (int i = 0; i < kBands; ++i)
            if (on(i)) all.push_back(coefficients(i, rate));
        const auto lineY = [&](double gain) {
            return (std::max)(s.top, (std::min)(s.bottom, at.y(20.0 * std::log10((std::max)(1e-6, gain)))));
        };
        constexpr int kSteps = 360;
        std::vector<D2D1_POINT_2F> total, one;
        const Coefficients chosen = selected_ >= 0 ? coefficients(selected_, rate) : Coefficients{};
        for (int i = 0; i <= kSteps; ++i) {
            const double t = static_cast<double>(i) / kSteps, hz = freqHz(t);
            const float x = s.left + static_cast<float>(t) * (s.right - s.left);
            double gain = std::pow(10.0, plain(kOutput) / 20.0);
            for (const Coefficients& band : all) gain *= magnitude(band, hz, rate);
            total.push_back(D2D1::Point2F(x, lineY(gain)));
            if (selected_ >= 0) one.push_back(D2D1::Point2F(x, lineY(magnitude(chosen, hz, rate))));
        }
        if (selected_ >= 0) {
            c.area(one, at.y(0.0), bandColor(selected_, 0.22f));
            c.curve(one, bandColor(selected_, 0.8f), 1.2f * u);
        }
        c.curve(total, bypass ? kDim : kText, 2.2f * u);

        for (int i = 0; i < kBands; ++i) {
            if (!on(i)) continue;
            const D2D1_POINT_2F p = node(at, i);
            if (i == selected_) c.circle(p.x, p.y, 14 * u, bandColor(i, 0.3f));
            c.circle(p.x, p.y, 9 * u, bypass ? kDim : bandColor(i));
            c.text(std::to_wstring(i + 1).c_str(), D2D1::RectF(p.x - 10 * u, p.y - 8 * u, p.x + 10 * u, p.y + 8 * u), 10.0f * u,
                   kBack, Align::Center, true);
        }
    }
    Coefficients coefficients(int band, double rate) const {
        return design(shapeOf(band), plain(id(band, kFreq)), plain(id(band, kGain)), plain(id(band, kQ)), rate);
    }

    // 下の帯。掛ける所、3つのつまみ、削除、出力。点を選んでいない間は沈める
    void drawBar(Canvas& c, const Layout& at) {
        const float u = at.unit;
        const bool any = selected_ >= 0;
        const Color accent = any ? bandColor(selected_) : kTrack;
        static const wchar_t* channels[kChannels] = {L"ST", L"M", L"S", L"L", L"R"};
        for (int i = 0; i < kChannels; ++i) {
            const bool chosen = any && channelOf(effect_.value(id(selected_, kChannel))) == i;
            c.fill(at.channels[i], chosen ? kPressed : kCard, 5 * u);
            c.text(channels[i], at.channels[i], 11.0f * u, chosen ? accent : any ? kDim : kTrack, Align::Center, true);
        }
        static const wchar_t* names[4] = {L"FREQ", L"GAIN", L"Q", L"OUTPUT"};
        for (int i = 0; i < 4; ++i) drawKnob(c, at, i, names[i]);

        // ゴミ箱
        const float x = (at.remove.left + at.remove.right) / 2, y = (at.remove.top + at.remove.bottom) / 2;
        const Color color = any ? kDim : kTrack;
        c.fill(at.remove, kCard, 5 * u);
        c.line(x - 8 * u, y - 6 * u, x + 8 * u, y - 6 * u, color, 1.6f * u);
        c.line(x - 3 * u, y - 9 * u, x + 3 * u, y - 9 * u, color, 1.6f * u);
        c.curve({D2D1::Point2F(x - 6 * u, y - 6 * u), D2D1::Point2F(x - 5 * u, y + 9 * u), D2D1::Point2F(x + 5 * u, y + 9 * u),
                 D2D1::Point2F(x + 6 * u, y - 6 * u)},
                color, 1.6f * u);
    }

    void drawChoices(Canvas& c, const Layout& at) {
        if (!open_) return;
        const float u = at.unit;
        const D2D1_RECT_F box = at.choices(openX_, openY_);
        c.fill(D2D1::RectF(box.left - u, box.top - u, box.right + u, box.bottom + u), kPressed, 8 * u);
        c.fill(box, kCard, 7 * u);
        const bool existing = target_ >= 0 && on(target_);
        for (int i = 0; i < kTypes; ++i) {
            const D2D1_RECT_F r = at.choice(box, i);
            const bool chosen = existing && shapeOf(target_) == i;
            c.fill(r, chosen ? kPressed : kWell, 5 * u);  // 区切らないと隣の線とつながって見える
            drawShape(c, r, i, chosen ? bandColor(target_) : kText, u);
        }
    }

    // 形を線の絵で示す
    static void drawShape(Canvas& c, const D2D1_RECT_F& r, int type, Color color, float u) {
        static const float shapes[kTypes][14] = {
            {0, 10, 6, 10, 9, 7, 12, 2, 15, 7, 18, 10, 24, 10},  // 山
            {0, 3, 7, 3, 10, 5, 13, 10, 16, 12, 20, 12, 24, 12}, // 低域の棚
            {0, 12, 4, 12, 8, 12, 11, 10, 14, 5, 17, 3, 24, 3},  // 高域の棚
            {0, 14, 3, 11, 6, 7, 9, 5, 13, 4, 18, 4, 24, 4},     // 低域を切る
            {0, 4, 6, 4, 11, 4, 15, 5, 18, 7, 21, 11, 24, 14},   // 高域を切る
            {0, 4, 8, 4, 10, 6, 12, 14, 14, 6, 16, 4, 24, 4},    // ノッチ
        };
        const float left = (r.left + r.right) / 2 - 12 * u, top = (r.top + r.bottom) / 2 - 8 * u;
        std::vector<D2D1_POINT_2F> line;
        for (int i = 0; i < 7; ++i) line.push_back(D2D1::Point2F(left + shapes[type][i * 2] * u, top + shapes[type][i * 2 + 1] * u));
        c.curve(line, color, 1.8f * u);
    }

    void drawKnob(Canvas& c, const Layout& at, int knob, const wchar_t* name) {
        const float u = at.unit, x = at.knobX[knob], y = at.knobY, r = at.knobRadius;
        const bool usable = knob == 3 || (selected_ >= 0 && (knob != 1 || usesGain(shapeOf(selected_))));
        const int param = knob == 3 || selected_ >= 0 ? knobId(knob) : -1;
        const float v = usable ? static_cast<float>(effect_.value(param)) : 0.0f;
        c.circle(x, y, r * 0.86f, kWell);
        c.circle(x, y, r * 0.78f, Color{0x1f2126});
        c.arc(x, y, r * 1.1f, 135.0f, 405.0f, kTrack, 2.5f * u);
        const Color accent = knob == 3 ? kSignal : selected_ >= 0 ? bandColor(selected_) : kDim;
        // 量と出力は真ん中から、ほかは左端から伸びる
        const float zero = knob == 1 || knob == 3 ? 270.0f : 135.0f, to = 135.0f + 270.0f * v;
        if (usable) {
            c.arc(x, y, r * 1.1f, (std::min)(zero, to), (std::max)(zero, to), accent, 3.0f * u);
            const float a = to * 3.14159265f / 180.0f;
            c.line(x + std::cos(a) * r * 0.25f, y + std::sin(a) * r * 0.25f, x + std::cos(a) * r * 0.66f, y + std::sin(a) * r * 0.66f,
                   kText, 2.2f * u);
        }
        c.text(name, D2D1::RectF(x - 45 * u, y - 45 * u, x + 45 * u, y - 28 * u), 10.0f * u, kDim, Align::Center, true);
        wchar_t value[24] = L"-";
        if (usable) {
            const double p = plain(param);
            if (knob == 0 && p >= 1000.0) std::swprintf(value, 24, L"%.2f kHz", p / 1000.0);
            else if (knob == 0) std::swprintf(value, 24, L"%.0f Hz", p);
            else if (knob == 2) std::swprintf(value, 24, L"%.2f", p);
            else std::swprintf(value, 24, L"%.1f dB", std::abs(p) < 0.05 ? 0.0 : p);
        }
        c.text(value, D2D1::RectF(x - 45 * u, y + 27 * u, x + 45 * u, y + 46 * u), 12.0f * u, usable ? kText : kDim);
    }

    Effect& effect_;
    Spectrum spectrum_;
    int selected_ = -1, node_ = -1, knob_ = -1, grabbed_ = kBell;
    float lastX_ = 0.0f, lastY_ = 0.0f;
    bool open_ = false;  // 形の一覧を出しているか
    int target_ = -1;    // 一覧の相手。-1 なら新しく作る
    float openX_ = 0.0f, openY_ = 0.0f;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<EqPanel>(effect); }

}  // namespace dropa::fx::eq
