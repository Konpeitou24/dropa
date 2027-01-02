// EQ の画面。グラフの好きな所を押すと点が増え、引くと周波数と量が変わる。
// 選んだ点のそばに設定の板、左右に幅のつまみ、右に入出力のメーターを出す
#include "EqPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "EqFilter.h"
#include "EqLayout.h"
#include "Logo.h"
#include "Spectrum.h"

namespace dropa::fx::eq {
namespace {

constexpr float kBottom = -60.0f;  // メーターの下端の dB
bool usesGain(int type) { return type == kBell || type == kLowShelf || type == kHighShelf; }

// 形を線の絵で示す。カットは切れ方ごとに角度を変え、12・24・48 は数も添える
void drawShape(Canvas& c, const D2D1_RECT_F& r, int type, int slope, Color color, float u) {
    static const float shapes[][14] = {
        {0, 10, 6, 10, 9, 7, 12, 2, 15, 7, 18, 10, 24, 10},   // 山
        {0, 3, 7, 3, 10, 5, 13, 10, 16, 12, 20, 12, 24, 12},  // 低域の棚
        {0, 12, 4, 12, 8, 12, 11, 10, 14, 5, 17, 3, 24, 3},   // 高域の棚
        {0, 4, 8, 4, 10, 6, 12, 14, 14, 6, 16, 4, 24, 4},     // ノッチ
        {2, 14, 6, 6, 9, 0, 12, 1, 15, 5, 18, 6, 22, 6},      // 山が出るカット
        {0, 14, 3, 11, 6, 8, 9, 6, 13, 5, 18, 5, 22, 5},      // 12
        {4, 14, 6, 10, 8, 7, 11, 5, 14, 5, 18, 5, 22, 5},     // 24
        {7, 14, 8, 10, 9, 6, 11, 5, 14, 5, 18, 5, 22, 5},     // 48
        {8, 14, 8, 11, 8, 5, 8, 5, 12, 5, 18, 5, 22, 5},      // 直角
    };
    const bool cut = isCut(type);
    const int shape = cut ? 4 + slope : type == kNotch ? 3 : type;
    const bool mirrored = type == kHighCut;
    const bool numbered = cut && slope >= kDb12 && slope <= kDb48 && r.bottom - r.top >= 30 * u;
    const float left = (r.left + r.right) / 2 - 12 * u, top = (r.top + r.bottom) / 2 - (numbered ? 12 : 8) * u;
    std::vector<D2D1_POINT_2F> line;
    for (int i = 0; i < 7; ++i) {
        const float x = shapes[shape][i * 2];
        line.push_back(D2D1::Point2F(left + (mirrored ? 24 - x : x) * u, top + shapes[shape][i * 2 + 1] * u));
    }
    // 角の鋭い絵は、つなぎ目がはみ出さないように1本ずつ引く
    for (size_t i = 1; i < line.size(); ++i) c.line(line[i - 1].x, line[i - 1].y, line[i].x, line[i].y, color, 1.8f * u);
    if (!numbered) return;
    static const wchar_t* names[] = {L"12", L"24", L"48"};
    c.text(names[slope - kDb12], D2D1::RectF(r.left, r.bottom - 13 * u, r.right, r.bottom - 1 * u), 9.0f * u, kDim);
}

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
        drawLogo(c, 16 * at.unit, 13 * at.unit, 1.0f * at.unit);
        drawGraph(c, at);
        drawMeters(c, at);
        drawRates(c, at);
        if (cardShown()) drawCard(c, card(at));
        drawChoices(c, at);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        lastX_ = x;
        lastY_ = y;
        if (open_) return pick(at, x, y);
        if (inside(at.bypass, x, y)) return set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
        for (int i = 0; i < kOversamples; ++i)
            if (inside(at.rates[i], x, y)) return set(kOversample, stagesValue(i));
        if (inside(at.inPeak, x, y)) return void(held_[0] = held_[1] = kBottom);
        if (inside(at.outPeak, x, y)) return void(held_[2] = held_[3] = kBottom);
        if (onOutput(at, x, y)) return hold(kOutput);
        if (cardShown()) {
            const CardLayout k = card(at);
            if (inside(k.all, x, y)) return pressCard(k, x, y);
        }
        if (const int side = handleAt(at, x, y); side != 0) {
            side_ = side;
            return hold(id(selected_, kQ));
        }
        if (!inside(at.screen, x, y)) return void(selected_ = -1);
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
        const D2D1_RECT_F& s = at.screen;
        if (side_ != 0) return nudge(knob_, -side_ * dx / (200.0 * at.unit) * slow);  // 外へ引くほど広い
        if (knob_ == kOutput) return nudge(knob_, -dy / (at.out.bottom - at.out.top) * slow);
        if (knob_ >= 0) return nudge(knob_, -dy / (180.0 * at.unit) * slow);
        if (node_ < 0) return;
        // 点は指に付いてくる。Shift は細かく動かす
        nudge(id(node_, kFreq), dx / (s.right - s.left) * slow);
        if (usesGain(shapeOf(node_))) nudge(id(node_, kGain), gainValue(-dy / ((s.bottom - s.top) / 2) * kRange * slow) - 0.5);
        else if (usesQ(node_)) nudge(id(node_, kQ), -dy / (220.0 * at.unit) * slow);
    }

    void release() override {
        if (knob_ >= 0) effect_.endEdit(knob_);
        if (node_ >= 0) {
            effect_.endEdit(id(node_, kFreq));
            effect_.endEdit(id(node_, usesGain(grabbed_) ? kGain : kQ));
        }
        knob_ = node_ = -1;
        side_ = 0;
    }

    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        release();
        open_ = false;
        if (onOutput(at, x, y)) return reset(kOutput);
        if (cardShown()) {
            const CardLayout k = card(at);
            for (int i = 0; i < 3; ++i)
                if (inside(k.values[i], x, y)) return reset(id(selected_, kFreq + i));
        }
        if (inside(at.screen, x, y))
            if (const int node = nodeAt(at, x, y); node >= 0) return removeBand(node);
        press(x, y, w, h);
    }

    void wheel(float x, float y, float w, float h, float steps, bool fine) override {
        const Layout at(w, h);
        open_ = false;
        const double step = (fine ? 0.01 : 0.05) * steps;
        if (node_ >= 0) {
            if (usesQ(node_)) nudge(id(node_, kQ), step);
            return;
        }
        if (knob_ >= 0) return;
        if (onOutput(at, x, y)) return set(kOutput, effect_.value(kOutput) + (fine ? 0.002 : 0.0104) * steps);
        if (cardShown()) {
            const CardLayout k = card(at);
            for (int i = 0; i < 3; ++i)
                if (inside(k.values[i], x, y)) return set(id(selected_, kFreq + i), effect_.value(id(selected_, kFreq + i)) + step / 5);
        }
        if (!inside(at.screen, x, y)) return;
        const int node = nodeAt(at, x, y);
        if (node >= 0) selected_ = node;
        if (selected_ >= 0 && usesQ(selected_)) set(id(selected_, kQ), effect_.value(id(selected_, kQ)) + step);
    }

    // 点の上なら、その点の形を変える。何もない所なら、選んだ形の点をそこに作る
    void menu(float x, float y, float w, float h) override {
        const Layout at(w, h);
        open_ = false;
        if (!inside(at.screen, x, y)) return;
        target_ = nodeAt(at, x, y);
        if (target_ >= 0) selected_ = target_;
        openX_ = x;
        openY_ = y;
        open_ = true;
    }

    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (open_) return inside(at.choices(openX_, openY_), x, y) ? IDC_HAND : IDC_ARROW;
        if (inside(at.bypass, x, y)) return IDC_HAND;
        for (const auto& r : at.rates)
            if (inside(r, x, y)) return IDC_HAND;
        if (onOutput(at, x, y)) return IDC_SIZENS;
        if (cardShown()) {
            const CardLayout k = card(at);
            for (const auto& r : k.values)
                if (inside(r, x, y)) return IDC_SIZENS;
            if (inside(k.all, x, y)) return IDC_HAND;
        }
        if (handleAt(at, x, y) != 0) return IDC_SIZEWE;
        if (!inside(at.screen, x, y)) return IDC_ARROW;
        return nodeAt(at, x, y) >= 0 ? IDC_SIZEALL : IDC_CROSS;
    }

    // Backspace で選んでいる点を消す。Esc は一覧や板を閉じる
    void type(wchar_t key) override {
        if (key == 27) {
            if (open_) open_ = false;
            else selected_ = -1;
        }
        if (key == L'\b' && selected_ >= 0 && node_ < 0) removeBand(selected_);
    }

private:
    bool on(int band) const { return effect_.value(id(band, kOn)) >= 0.5; }
    int shapeOf(int band) const { return typeOf(effect_.value(id(band, kType))); }
    int slopeAt(int band) const { return slopeOf(effect_.value(kSlope + band)); }
    // 決まった切れ方のカットには幅が無い
    bool usesQ(int band) const { return !isCut(shapeOf(band)) || slopeAt(band) == kAnalog; }
    double plain(int param) const { return effect_.info().params[param].plain(effect_.value(param)); }

    void set(int param, double value) {
        effect_.beginEdit(param);
        effect_.performEdit(param, value);
        effect_.endEdit(param);
    }
    void reset(int param) { set(param, effect_.info().params[param].initial); }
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
            set(kSlope + band, slopeValue(kAnalog));
            set(id(band, kOn), 1.0);
            return band;
        }
        return -1;
    }
    void removeBand(int band) {
        set(id(band, kOn), 0.0);
        if (selected_ == band) selected_ = -1;
    }

    // 一覧を開いている時の左クリック。外を押した時は閉じるだけ
    void pick(const Layout& at, float x, float y) {
        open_ = false;
        const D2D1_RECT_F list = at.choices(openX_, openY_);
        for (int i = 0; i < kShapeCount; ++i) {
            if (!inside(at.choice(list, i), x, y)) continue;
            const Shape& shape = kShapes[i];
            if (target_ < 0) {
                target_ = add(at.hz(openX_), at.db(openY_));
                if (target_ < 0) return;
                selected_ = target_;
                if (isCut(shape.type)) set(id(target_, kQ), qValue(0.71));
            }
            if (!on(target_)) return;
            set(id(target_, kType), typeValue(shape.type));
            set(kSlope + target_, slopeValue(shape.slope));
        }
    }

    // 点を引いている間は板を隠して、線を見やすくする
    bool cardShown() const { return selected_ >= 0 && on(selected_) && node_ < 0 && !open_; }
    // 板の値を引いている間は、板を動かさない
    CardLayout card(const Layout& at) const {
        const bool still = knob_ >= 0 && knob_ != kOutput && side_ == 0;
        const D2D1_POINT_2F p = still ? D2D1::Point2F(at.x(heldHz_), at.y(heldDb_)) : node(at, selected_);
        return at.card(p.x, p.y);
    }
    void pressCard(const CardLayout& k, float x, float y) {
        if (inside(k.shape, x, y)) {
            target_ = selected_;
            openX_ = (k.shape.left + k.shape.right) / 2;
            openY_ = k.all.bottom;
            open_ = true;
            return;
        }
        for (int i = 0; i < kChannels; ++i)
            if (inside(k.channels[i], x, y)) return set(id(selected_, kChannel), channelValue(i));
        if (inside(k.remove, x, y)) return removeBand(selected_);
        for (int i = 0; i < 3; ++i) {
            if (!inside(k.values[i], x, y) || (i == 1 && !usesGain(shapeOf(selected_))) || (i == 2 && !usesQ(selected_))) continue;
            heldHz_ = plain(id(selected_, kFreq));
            heldDb_ = usesGain(shapeOf(selected_)) ? plain(id(selected_, kGain)) : 0.0;
            return hold(id(selected_, kFreq + i));
        }
    }

    // 点の位置。量を持たない形は 0dB の線に置く
    D2D1_POINT_2F node(const Layout& at, int band) const {
        return D2D1::Point2F(at.x(plain(id(band, kFreq))), at.y(usesGain(shapeOf(band)) ? plain(id(band, kGain)) : 0.0));
    }
    int nodeAt(const Layout& at, float x, float y) const {
        int found = -1;
        float nearest = 12.0f * at.unit;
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
    // 幅のつまみ。点の左右に、効いている幅の分だけ離して置く
    D2D1_POINT_2F handle(const Layout& at, int side) const {
        const D2D1_POINT_2F p = node(at, selected_);
        const double octaves = std::asinh(0.5 / plain(id(selected_, kQ))) / std::log(2.0);
        const float apart = static_cast<float>(octaves / std::log2(1000.0)) * (at.screen.right - at.screen.left);
        return D2D1::Point2F(p.x + side * (std::max)(18.0f * at.unit, apart), p.y);
    }
    int handleAt(const Layout& at, float x, float y) const {
        if (selected_ < 0 || !on(selected_) || !usesQ(selected_)) return 0;
        for (int side : {-1, 1}) {
            const D2D1_POINT_2F p = handle(at, side);
            if (std::hypot(x - p.x, y - p.y) <= 8.0f * at.unit) return side;
        }
        return 0;
    }
    bool onOutput(const Layout& at, float x, float y) const {
        const D2D1_RECT_F r = D2D1::RectF(at.out.left - 12 * at.unit, at.out.top - 4 * at.unit, at.out.right + 12 * at.unit,
                                          at.gain.bottom);
        return inside(r, x, y);
    }

    void drawGraph(Canvas& c, const Layout& at) {
        const float u = at.unit;
        const D2D1_RECT_F& s = at.screen;
        const bool bypass = effect_.value(kBypass) >= 0.5;
        c.fill(at.graph, kScreen, 6 * u);
        const Scope& scope = effect_.history().scope;
        // 線は音と同じく、上げた先の速さで計算する
        const double heard = scope.sampleRate.load(), rate = heard * (1 << stagesOf(effect_.value(kOversample)));

        static const std::pair<double, const wchar_t*> marks[] = {{40, L"40"},     {60, L"60"},     {100, L"100"},  {200, L"200"},
                                                                  {400, L"400"},   {600, L"600"},   {1000, L"1k"},  {2000, L"2k"},
                                                                  {4000, L"4k"},   {6000, L"6k"},   {10000, L"10k"}};
        for (const auto& [hz, name] : marks) {
            const float x = at.x(hz);
            c.line(x, s.top, x, s.bottom, Color{kDim.rgb, 0.12f}, 1.0f);
            c.text(name, D2D1::RectF(x - 20 * u, s.bottom + 3 * u, x + 20 * u, at.graph.bottom - 2 * u), 9.5f * u, kDim);
        }
        for (int db = -18; db <= 18; db += 6) {
            const float y = at.y(db);
            c.line(s.left, y, s.right, y, Color{kDim.rgb, db == 0 ? 0.4f : 0.12f}, 1.0f);
            const std::wstring name = (db > 0 ? L"+" : L"") + std::to_wstring(db);
            c.text(name.c_str(), D2D1::RectF(s.right, y - 7 * u, at.graph.right - 5 * u, y + 7 * u), 9.5f * u, kDim, Align::Right);
        }

        // 後ろに出ていく音の分布。高い音ほど小さく見えるので、少し傾けて描く
        spectrum_.update(scope);
        constexpr int kPoints = 420;
        std::vector<D2D1_POINT_2F> points;
        for (int i = 0; i <= kPoints; ++i) {
            const double t = static_cast<double>(i) / kPoints, half = 0.5 / kPoints;
            const float raw = spectrum_.level(freqHz(t - half), freqHz(t + half), heard);
            // 無音は傾けても底のままにする
            const float level = raw < -90.0f ? -200.0f : raw + static_cast<float>(4.5 * std::log2(freqHz(t) / 1000.0));
            const float part = (std::max)(0.0f, (std::min)(1.0f, (level + 84.0f) / 84.0f));
            points.push_back(D2D1::Point2F(s.left + static_cast<float>(t) * (s.right - s.left), s.bottom - part * (s.bottom - s.top)));
        }
        c.area(points, s.bottom, Color{kSignal.rgb, 0.10f});
        std::vector<D2D1_POINT_2F> run;  // 底に張り付いた所には線を引かない
        for (size_t i = 0; i < points.size(); ++i) {
            if (points[i].y < s.bottom - 0.5f) run.push_back(points[i]);
            if (run.size() > 1 && (points[i].y >= s.bottom - 0.5f || i + 1 == points.size())) c.curve(run, Color{kSignal.rgb, 0.5f}, 1.0f * u);
            if (points[i].y >= s.bottom - 0.5f) run.clear();
        }

        std::vector<Chain> all;
        std::vector<int> bands;
        for (int i = 0; i < kBands; ++i) {
            if (!on(i)) continue;
            bands.push_back(i);
            all.push_back(chain(shapeOf(i), slopeAt(i), plain(id(i, kFreq)), plain(id(i, kGain)), plain(id(i, kQ)), rate));
        }
        const auto lineY = [&](double gain) {
            return (std::max)(s.top, (std::min)(s.bottom, at.y(20.0 * std::log10((std::max)(1e-6, gain)))));
        };
        constexpr int kSteps = 360;
        std::vector<D2D1_POINT_2F> total;
        std::vector<std::vector<D2D1_POINT_2F>> each(all.size());
        for (int i = 0; i <= kSteps; ++i) {
            const double t = static_cast<double>(i) / kSteps, hz = freqHz(t);
            const float x = s.left + static_cast<float>(t) * (s.right - s.left);
            double gain = std::pow(10.0, plain(kOutput) / 20.0);
            for (size_t n = 0; n < all.size(); ++n) {
                const double one = magnitude(all[n], hz, rate);
                gain *= one;
                each[n].push_back(D2D1::Point2F(x, lineY(one)));
            }
            total.push_back(D2D1::Point2F(x, lineY(gain)));
        }
        // バンドごとの形を色で塗る。選んでいるものは濃くする
        for (size_t n = 0; n < all.size(); ++n) {
            const bool chosen = bands[n] == selected_;
            c.area(each[n], at.y(0.0), bandColor(bands[n], chosen ? 0.30f : 0.12f));
            if (chosen) c.curve(each[n], bandColor(bands[n], 0.95f), 1.4f * u);
        }
        c.curve(total, bypass ? kDim : kText, 2.0f * u);

        if (selected_ >= 0 && on(selected_) && usesQ(selected_)) {
            for (int side : {-1, 1}) {
                const D2D1_POINT_2F p = handle(at, side);
                c.fill(box(p.x - 4 * u, p.y - 4 * u, 8 * u, 8 * u), bandColor(selected_), 2 * u);
            }
        }
        for (int i : bands) {
            const D2D1_POINT_2F p = node(at, i);
            const Color color = bypass ? kDim : bandColor(i);
            if (i == selected_) c.circle(p.x, p.y, 13 * u, bandColor(i, 0.25f));
            c.circle(p.x, p.y, 7.5f * u, color);
            c.circle(p.x, p.y, 5.0f * u, i == selected_ ? kText : kScreen);
        }
    }

    void drawCard(Canvas& c, const CardLayout& k) {
        const float u = (k.all.right - k.all.left) / 240.0f;
        const Color accent = bandColor(selected_);
        c.fill(D2D1::RectF(k.all.left - u, k.all.top - u, k.all.right + u, k.all.bottom + u), kPressed, 9 * u);
        c.fill(k.all, Color{kCard.rgb, 0.97f}, 8 * u);
        c.fill(k.shape, kScreen, 5 * u);
        drawShape(c, k.shape, shapeOf(selected_), slopeAt(selected_), accent, u);
        static const wchar_t* channels[kChannels] = {L"ST", L"M", L"S", L"L", L"R"};
        for (int i = 0; i < kChannels; ++i) {
            const bool chosen = channelOf(effect_.value(id(selected_, kChannel))) == i;
            if (chosen) c.fill(k.channels[i], kPressed, 5 * u);
            c.text(channels[i], k.channels[i], 10.5f * u, chosen ? accent : kDim, Align::Center, true);
        }
        const float x = (k.remove.left + k.remove.right) / 2, y = (k.remove.top + k.remove.bottom) / 2;
        c.line(x - 5 * u, y - 5 * u, x + 5 * u, y + 5 * u, kDim, 1.6f * u);
        c.line(x - 5 * u, y + 5 * u, x + 5 * u, y - 5 * u, kDim, 1.6f * u);
        static const wchar_t* names[3] = {L"Freq", L"Gain", L"Q"};
        for (int i = 0; i < 3; ++i) {
            const D2D1_RECT_F& r = k.values[i];
            const bool usable = (i != 1 || usesGain(shapeOf(selected_))) && (i != 2 || usesQ(selected_));
            wchar_t value[24] = L"-";
            if (usable) {
                const double p = plain(id(selected_, kFreq + i));
                if (i == 0 && p >= 1000.0) std::swprintf(value, 24, L"%.2f kHz", p / 1000.0);
                else if (i == 0) std::swprintf(value, 24, L"%.0f Hz", p);
                else if (i == 2) std::swprintf(value, 24, L"%.2f", p);
                else std::swprintf(value, 24, L"%.1f dB", std::abs(p) < 0.05 ? 0.0 : p);
            }
            c.fill(r, kScreen, 5 * u);
            c.text(names[i], D2D1::RectF(r.left, r.top + 3 * u, r.right, r.top + 17 * u), 9.5f * u, kDim);
            c.text(value, D2D1::RectF(r.left, r.top + 18 * u, r.right, r.bottom - 4 * u), 12.5f * u, usable ? kText : kDim,
                   Align::Center, true);
        }
    }

    // 入力と出力の大きさ。上の数字は一番大きかった値で、押すと消える。出力の横の印で音量を変える
    void drawMeters(Canvas& c, const Layout& at) {
        const float u = at.unit;
        const History& history = effect_.history();
        for (int m = 0; m < 4; ++m) {
            const float peak = history.takeMeter(m);
            const float db = peak > 0.0f ? 20.0f * std::log10(peak) : kBottom;
            shown_[m] = (std::max)((std::max)(db, shown_[m] - 0.7f), kBottom);
            held_[m] = (std::max)(held_[m], db);
        }
        const D2D1_RECT_F* meters[2] = {&at.in, &at.out};
        const D2D1_RECT_F* peaks[2] = {&at.inPeak, &at.outPeak};
        static const wchar_t* names[2] = {L"IN", L"OUT"};
        for (int side = 0; side < 2; ++side) {
            const D2D1_RECT_F& r = *meters[side];
            const float wide = (r.right - r.left - 3 * u) / 2;
            for (int ch = 0; ch < 2; ++ch) {
                const float left = r.left + ch * (wide + 3 * u), db = shown_[side * 2 + ch];
                const float part = (std::min)(1.0f, (db - kBottom) / -kBottom);
                c.fill(box(left, r.top, wide, r.bottom - r.top), kScreen, 2 * u);
                if (part > 0.0f)
                    c.fill(D2D1::RectF(left, r.bottom - part * (r.bottom - r.top), left + wide, r.bottom), db > 0.0f ? kOver : kAccent, 2 * u);
            }
            const float most = (std::max)(held_[side * 2], held_[side * 2 + 1]);
            wchar_t value[16] = L"-";
            if (most > kBottom) std::swprintf(value, 16, L"%.1f", most);
            c.fill(*peaks[side], kScreen, 4 * u);
            c.text(value, *peaks[side], 11.0f * u, most > 0.0f ? kOver : kText);
            c.text(names[side], D2D1::RectF(r.left - 12 * u, r.bottom + 3 * u, r.right + 12 * u, r.bottom + 17 * u), 10.0f * u, kDim,
                   Align::Center, true);
        }
        const float y = at.out.bottom - static_cast<float>(effect_.value(kOutput)) * (at.out.bottom - at.out.top);
        c.line(at.out.left - 4 * u, y, at.out.right + 4 * u, y, kText, 2.0f * u);
        c.fill(box(at.out.right + 4 * u, y - 5 * u, 8 * u, 10 * u), kText, 2 * u);
        wchar_t gain[16];
        const double p = plain(kOutput);
        std::swprintf(gain, 16, L"%.1f dB", std::abs(p) < 0.05 ? 0.0 : p);
        c.text(gain, at.gain, 11.0f * u, kText);

        const bool bypass = effect_.value(kBypass) >= 0.5;
        c.fill(at.bypass, bypass ? Color{0xe8a84f} : kCard, 5 * u);
        c.text(L"BYPASS", at.bypass, 11.0f * u, bypass ? kScreen : kText, Align::Center, true);
    }

    void drawRates(Canvas& c, const Layout& at) {
        const float u = at.unit;
        static const wchar_t* names[kOversamples] = {L"1x", L"2x", L"4x", L"8x"};
        c.text(L"OVERSAMPLING", D2D1::RectF(at.rates[0].left - 120 * u, at.rates[0].top, at.rates[0].left - 8 * u, at.rates[0].bottom),
               10.0f * u, kDim, Align::Right, true);
        for (int i = 0; i < kOversamples; ++i) {
            const bool chosen = stagesOf(effect_.value(kOversample)) == i;
            c.fill(at.rates[i], chosen ? kPressed : kCard, 5 * u);
            c.text(names[i], at.rates[i], 10.5f * u, chosen ? kAccent : kDim, Align::Center, true);
        }
    }

    void drawChoices(Canvas& c, const Layout& at) {
        if (!open_) return;
        const float u = at.unit;
        const D2D1_RECT_F list = at.choices(openX_, openY_);
        c.fill(D2D1::RectF(list.left - u, list.top - u, list.right + u, list.bottom + u), kPressed, 8 * u);
        c.fill(list, kCard, 7 * u);
        const bool existing = target_ >= 0 && on(target_);
        for (int i = 0; i < kShapeCount; ++i) {
            const Shape& shape = kShapes[i];
            const D2D1_RECT_F r = at.choice(list, i);
            const bool chosen = existing && shapeOf(target_) == shape.type && (!isCut(shape.type) || slopeAt(target_) == shape.slope);
            c.fill(r, chosen ? kPressed : kScreen, 5 * u);  // 区切らないと隣の線とつながって見える
            drawShape(c, r, shape.type, shape.slope, chosen ? bandColor(target_) : kText, u);
        }
    }

    Effect& effect_;
    Spectrum spectrum_;
    int selected_ = -1, node_ = -1, knob_ = -1, grabbed_ = kBell, side_ = 0;
    float lastX_ = 0.0f, lastY_ = 0.0f;
    bool open_ = false;  // 形の一覧を出しているか
    int target_ = -1;    // 一覧の相手。-1 なら新しく作る
    float openX_ = 0.0f, openY_ = 0.0f;
    double heldHz_ = 0.0, heldDb_ = 0.0;
    float shown_[4] = {kBottom, kBottom, kBottom, kBottom}, held_[4] = {kBottom, kBottom, kBottom, kBottom};
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<EqPanel>(effect); }

}  // namespace dropa::fx::eq
