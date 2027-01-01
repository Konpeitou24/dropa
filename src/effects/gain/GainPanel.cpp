// Gain の画面。大きなつまみの左右に、入った音と出る音のメーター。数字を押すと打ち込める。AUTO は聞いて合わせる
#include "GainPanel.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <optional>
#include <cwctype>
#include <string>

#include "GainAuto.h"
#include "GainParams.h"

namespace dropa::fx::gain {
namespace {

// Dropa 本体と同じ、つや消しの色。光らせない
const Color kBack{0x141518}, kWell{0x0e0f12}, kCard{0x1b1d21}, kCap{0x1f2126}, kOn{0x2b2e34}, kText{0xd9dce1}, kDim{0x7d828b};
const Color kSignal{0x6fb7d6}, kOver{0xe5484d}, kTrack{0x23252a};

constexpr float kTopDb = 6.0f, kBottomDb = -48.0f;  // メーターの幅
constexpr float kPi = 3.14159265f;

struct Layout {
    float unit, cx, cy, radius;
    D2D1_RECT_F power, in, out, value, listen;
    Layout(float w, float h) {
        unit = (std::min)(w / kViewWidth, h / kViewHeight);
        const float side = (std::max)(0.0f, (w - h * 0.95f) / 2);  // 横に広げても、中身は散らさない
        const float pad = side + 18.0f * unit, button = 30.0f * unit, meter = 14.0f * unit;
        power = D2D1::RectF(w - pad - button, 14 * unit, w - pad, 14 * unit + button);
        const float top = 78.0f * unit, bottom = h - 96.0f * unit;
        in = D2D1::RectF(pad, top, pad + meter, bottom);
        out = D2D1::RectF(w - pad - meter, top, w - pad, bottom);
        cx = w / 2;
        cy = (top + bottom) / 2;
        radius = (std::min)(82.0f * unit, (bottom - top) * 0.42f);
        value = D2D1::RectF(cx - 96 * unit, h - 66 * unit, cx + 24 * unit, h - 24 * unit);
        listen = D2D1::RectF(cx + 34 * unit, h - 66 * unit, cx + 96 * unit, h - 24 * unit);
    }
};

bool inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; }
float toDb(float amp) { return amp > 1e-5f ? 20.0f * std::log10(amp) : -100.0f; }

class GainPanel : public Panel {
public:
    explicit GainPanel(Effect& effect) : effect_(effect) {}

    void draw(Canvas& c, float w, float h) override {
        follow();
        const Layout at(w, h);
        const bool bypass = effect_.value(kBypass) >= 0.5;
        c.clear(kBack);
        c.text(L"GAIN", D2D1::RectF(at.in.left, at.power.top, at.cx, at.power.bottom), 20.0f * at.unit, kText, Align::Left, true);
        drawPower(c, at, bypass);
        float in = 0.0f, out = 0.0f;
        const unsigned count = effect_.history().count();
        for (unsigned i = 1; i <= (std::min)(count, 3u); ++i) {
            const Frame f = effect_.history().at(count - i);
            in = (std::max)(in, f.in);
            out = (std::max)(out, f.out);
        }
        drawMeter(c, at, at.in, L"IN", in, inPeak_);
        drawMeter(c, at, at.out, L"OUT", out, outPeak_);
        drawKnob(c, at, bypass);
        drawValue(c, at, bypass);
        drawListen(c, at);
    }

    void press(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (editing_ && !inside(at.value, x, y)) commit();
        if (inside(at.power, x, y)) return set(kBypass, effect_.value(kBypass) >= 0.5 ? 0.0 : 1.0);
        if (inside(at.listen, x, y)) return toggleListen();
        if (inside(at.value, x, y)) {
            stopAuto();
            editing_ = true;
            typed_.clear();
            return;
        }
        if (inside(at.in, x, y) || inside(at.out, x, y)) return clearPeaks();
        if (!onKnob(at, x, y)) return;
        stopAuto();
        active_ = true;
        lastY_ = y;
        effect_.beginEdit(kGain);
    }

    void drag(float, float y, float w, float h, bool fine) override {
        if (!active_) return;
        const double step = (lastY_ - y) / (Layout(w, h).radius * 3.0f) * (fine ? 0.2 : 1.0);
        lastY_ = y;
        effect_.performEdit(kGain, effect_.value(kGain) + step);
    }

    void release() override {
        if (active_) effect_.endEdit(kGain);
        active_ = false;
    }

    void doubleClick(float x, float y, float w, float h) override {
        const Layout at(w, h);
        if (!onKnob(at, x, y)) return press(x, y, w, h);
        release();
        stopAuto();
        set(kGain, 0.5);
    }

    void wheel(float, float, float, float, float steps, bool fine) override {
        if (active_) return;
        editing_ = false;
        stopAuto();
        set(kGain, gainValue(std::round((gainDb(effect_.value(kGain)) + steps * (fine ? 0.1 : 0.5)) * 10.0) / 10.0));
    }

    // 数字を打つ。Enter で決定、Esc でやめる
    void type(wchar_t key) override {
        if (!editing_) return;
        if (key == L'\r') return commit();
        if (key == 27) editing_ = false;
        else if (key == L'\b') {
            if (!typed_.empty()) typed_.pop_back();
        } else if (typed_.size() < 6 && (iswdigit(key) || key == L'.' || (typed_.empty() && (key == L'-' || key == L'+')))) {
            typed_ += key;
        }
    }

    LPCWSTR cursor(float x, float y, float w, float h) const override {
        const Layout at(w, h);
        if (inside(at.value, x, y)) return IDC_IBEAM;
        if (inside(at.listen, x, y) || inside(at.power, x, y) || inside(at.in, x, y) || inside(at.out, x, y)) return IDC_HAND;
        return onKnob(at, x, y) ? IDC_SIZENS : IDC_ARROW;
    }

private:
    struct Peak {
        float db = -100.0f;
    };

    static bool onKnob(const Layout& at, float x, float y) { return std::hypot(x - at.cx, y - at.cy) <= at.radius * 1.15f; }

    void set(int id, double value) {
        effect_.beginEdit(id);
        effect_.performEdit(id, value);
        effect_.endEdit(id);
    }

    void commit() {
        editing_ = false;
        wchar_t* end = nullptr;
        const double db = std::wcstod(typed_.c_str(), &end);
        if (end != typed_.c_str() && std::isfinite(db)) set(kGain, gainValue(db));
    }

    void toggleListen() {
        editing_ = false;
        if (listening_ || moving_) return stopAuto();
        listening_.emplace();
        seen_ = effect_.history().count();
    }

    void stopAuto() {
        listening_.reset();
        if (moving_) effect_.endEdit(kGain);
        moving_ = false;
    }

    // 画面の描き直しのたびに、新しい音を聞き、決まったらつまみをそこまで回す
    void follow() {
        if (listening_) {
            const unsigned count = effect_.history().count();
            seen_ = count - (std::min)(count - seen_, History::kSize);
            while (seen_ != count) listening_->add(effect_.history().at(seen_++));
            if (!listening_->done()) return;
            target_ = listening_->value();
            listening_.reset();
            if (effect_.value(kBypass) >= 0.5) set(kBypass, 0.0);
            moving_ = true;
            effect_.beginEdit(kGain);
        }
        if (!moving_) return;
        const double now = effect_.value(kGain), left = target_ - now;
        const bool arrived = std::abs(left) < 0.002;
        effect_.performEdit(kGain, arrived ? target_ : now + left * 0.25);
        if (arrived) stopAuto();
    }

    // 聞いている間は、輪が進み具合を示す。まだ音が無ければ、短い弧が回る
    void drawListen(Canvas& c, const Layout& at) {
        const D2D1_RECT_F& r = at.listen;
        const bool busy = listening_ || moving_;
        c.fill(r, busy ? kOn : kCard, 6 * at.unit);
        if (!busy) return c.text(L"AUTO", r, 13.0f * at.unit, kText, Align::Center, true);
        const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, radius = 13.0f * at.unit;
        const float done = listening_ ? listening_->progress() : 1.0f;
        c.arc(x, y, radius, 0.0f, 360.0f, kTrack, 3.0f * at.unit);
        const float turn = static_cast<float>(GetTickCount64() % 1200) * 0.3f;
        if (done > 0.0f) c.arc(x, y, radius, -90.0f, -90.0f + 360.0f * done, kSignal, 3.0f * at.unit);
        else c.arc(x, y, radius, turn, turn + 60.0f, kSignal, 3.0f * at.unit);
        const float half = 3.5f * at.unit;  // 押すとやめる
        c.fill(D2D1::RectF(x - half, y - half, x + half, y + half), kText, at.unit);
    }

    void clearPeaks() { inPeak_.db = outPeak_.db = -100.0f; }

    void drawPower(Canvas& c, const Layout& at, bool bypass) {
        const float x = (at.power.left + at.power.right) / 2, y = (at.power.top + at.power.bottom) / 2;
        const float r = (at.power.right - at.power.left) / 2;
        c.circle(x, y, r, bypass ? kCard : kOn);
        const Color icon = bypass ? kDim : kSignal;
        c.arc(x, y, r * 0.48f, -55.0f, 235.0f, icon, 2.0f * at.unit);
        c.line(x, y - r * 0.62f, x, y - r * 0.1f, icon, 2.0f * at.unit);
    }

    // 棒は今の大きさ、下の数字はいちばん大きかった値。0 dB を超えたら赤。押すと消える
    void drawMeter(Canvas& c, const Layout& at, const D2D1_RECT_F& r, const wchar_t* name, float amp, Peak& peak) {
        const float db = toDb(amp);
        peak.db = (std::max)(peak.db, db);
        const auto y = [&](float value) {
            const float t = (kTopDb - (std::max)(kBottomDb, (std::min)(kTopDb, value))) / (kTopDb - kBottomDb);
            return r.top + t * (r.bottom - r.top);
        };
        c.fill(r, kWell, 3 * at.unit);
        if (db > kBottomDb) {
            c.fill(D2D1::RectF(r.left, y(db), r.right, r.bottom), kSignal, 3 * at.unit);
            if (db > 0.0f) c.fill(D2D1::RectF(r.left, y(db), r.right, y(0.0f)), kOver, 2 * at.unit);
        }
        c.line(r.left, y(0.0f), r.right, y(0.0f), Color{kText.rgb, 0.5f}, 1.0f);
        const float wide = 14.0f * at.unit;
        c.text(name, D2D1::RectF(r.left - wide, r.top - 20 * at.unit, r.right + wide, r.top - 4 * at.unit), 10.0f * at.unit, kDim,
               Align::Center, true);
        wchar_t value[16];
        if (peak.db > -99.0f) std::swprintf(value, 16, L"%.1f", peak.db);
        else std::swprintf(value, 16, L"-");
        c.text(value, D2D1::RectF(r.left - wide, r.bottom + 4 * at.unit, r.right + wide, r.bottom + 20 * at.unit), 10.0f * at.unit,
               peak.db > 0.0f ? kOver : kDim);
    }

    // 真上が 0 dB。そこから回した向きに色が伸びる
    void drawKnob(Canvas& c, const Layout& at, bool bypass) {
        const float r = at.radius, u = at.unit;
        const float v = static_cast<float>(effect_.value(kGain));
        const float angle = 135.0f + 270.0f * v;
        const Color accent = bypass ? kDim : kSignal;
        c.arc(at.cx, at.cy, r, 135.0f, 405.0f, kTrack, 6.0f * u);
        c.arc(at.cx, at.cy, r, (std::min)(270.0f, angle), (std::max)(270.0f, angle), accent, 6.0f * u);
        for (int i = 0; i <= 8; ++i) {
            const float a = (135.0f + 270.0f * static_cast<float>(i) / 8.0f) * kPi / 180.0f;
            const float from = r + 8.0f * u, to = r + (i % 4 == 0 ? 15.0f : 11.0f) * u;
            c.line(at.cx + std::cos(a) * from, at.cy + std::sin(a) * from, at.cx + std::cos(a) * to, at.cy + std::sin(a) * to,
                   i == 4 ? kText : kDim, 1.5f * u);
        }
        c.circle(at.cx, at.cy, r * 0.8f, kWell);
        c.circle(at.cx, at.cy, r * 0.74f, active_ ? kOn : kCap);
        const float a = angle * kPi / 180.0f;
        c.line(at.cx + std::cos(a) * r * 0.36f, at.cy + std::sin(a) * r * 0.36f, at.cx + std::cos(a) * r * 0.64f,
               at.cy + std::sin(a) * r * 0.64f, bypass ? kDim : kText, 5.0f * u);
    }

    void drawValue(Canvas& c, const Layout& at, bool bypass) {
        c.fill(at.value, kWell, 6 * at.unit);
        if (editing_) c.stroke(at.value, kSignal, 1.5f * at.unit, 6 * at.unit);
        wchar_t text[32];
        if (editing_) {
            std::swprintf(text, 32, L"%ls%ls", typed_.c_str(), GetTickCount64() / 500 % 2 ? L"|" : L" ");
        } else {
            const double db = std::round(gainDb(effect_.value(kGain)) * 10.0) / 10.0;
            std::swprintf(text, 32, L"%ls%.1f dB", db > 0.0 ? L"+" : L"", db == 0.0 ? 0.0 : db);
        }
        c.text(text, at.value, 22.0f * at.unit, bypass ? kDim : kText, Align::Center, true);
    }

    Effect& effect_;
    bool active_ = false, editing_ = false;
    float lastY_ = 0.0f;
    std::optional<AutoLevel> listening_;
    bool moving_ = false;
    unsigned seen_ = 0;
    double target_ = 0.5;
    std::wstring typed_;
    Peak inPeak_, outPeak_;
};

}  // namespace

std::unique_ptr<Panel> makePanel(Effect& effect) { return std::make_unique<GainPanel>(effect); }

}  // namespace dropa::fx::gain
