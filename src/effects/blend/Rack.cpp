#include "Rack.h"

#include <cwchar>

#include "Logo.h"

namespace dropa::fx::blend {

std::array<hw::Knob, 5> Rack::knobs(const Place& at) const {
    const auto knob = [&](float x, float r, int id) { return hw::Knob{at.left + x * at.u, at.top + 228 * at.u, r * at.u, id, hw::Cap::Lower}; };
    return {knob(380, 21, ids_.mix), knob(160, 21, ids_.transformer), knob(236, 21, ids_.saturation), knob(308, 21, ids_.pressure),
            knob(448, 23, ids_.trueOut)};
}

bool Rack::find(const Place& at, float x, float y, hw::Knob& found) const {
    for (const hw::Knob& k : knobs(at))
        if (usable(k.id) && hw::on(k, x, y)) {
            found = k;
            return true;
        }
    return false;
}

void Rack::draw(Canvas& c, const Place& at) {
    const float u = at.u;
    static const wchar_t* names[5] = {L"MIX", L"TRANSFORMER", L"SATURATION", L"PRESSURE", L"TRUE OUT"};
    const auto list = knobs(at);
    for (int i = 0; i < 5; ++i) knobs_.draw(c, list[i], names[i], u, usable(list[i].id));
    drawLevels(c, at);
    const bool on = effect_.value(ids_.automatic) >= 0.5;
    const D2D1_RECT_F key = automatic(at);
    autoKey_.draw(c, key, on, autoPushed_, u);
    hw::letter(c, L"AUTO", (key.left + key.right) / 2, key.top - 10 * u, 7.5f * u, on ? hw::kAmber : hw::kText);
    drawOver(c, at);
    drawBlendLogo(c, at.left + 588 * u, at.top + 276 * u, 0.55f * u);
    hw::letter(c, L"IN", at.left + 70 * u, at.top + 246 * u, 7.5f * u, hw::kText);
}

bool Rack::press(const Place& at, float x, float y) {
    if (hw::inside(automatic(at), x, y)) {
        autoPushed_ = true;
        knobs_.set(ids_.automatic, effect_.value(ids_.automatic) >= 0.5 ? 0.0 : 1.0);
        return true;
    }
    hw::Knob k;
    if (!find(at, x, y, k)) return false;
    knobs_.press(k, y);
    return true;
}

void Rack::release() {
    autoPushed_ = false;
    knobs_.release();
}

void Rack::doubleClick(const Place& at, float x, float y) {
    hw::Knob k;
    if (find(at, x, y, k)) knobs_.reset(k);
}

void Rack::wheel(const Place& at, float x, float y, float steps, bool fine) {
    hw::Knob k;
    if (find(at, x, y, k)) knobs_.wheel(k, steps, fine);
}

LPCWSTR Rack::cursor(const Place& at, float x, float y) const {
    if (hw::inside(automatic(at), x, y)) return IDC_HAND;
    hw::Knob k;
    return find(at, x, y, k) ? IDC_SIZENS : nullptr;
}

// 左右の出力を並んだ明かりで出し、一番大きかった値を数字にする
void Rack::drawLevels(Canvas& c, const Place& at) {
    const float u = at.u;
    const Color red{0xff4a4a};
    const D2D1_RECT_F r = at.at(520, 204, 104, 48);
    c.fill(D2D1::RectF(r.left - 3 * u, r.top - 3 * u, r.right + 3 * u, r.bottom + 3 * u), Color{0x050506}, 4 * u);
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
            const Color colour = mark >= -2 ? red : mark >= -12 ? Color{0xe8c14a} : Color{0x5ad17a};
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
        c.line(x, r.top + 23 * u, x, r.top + 25 * u, hw::kDim, 0.8f * u);
        wchar_t number[8];
        std::swprintf(number, 8, L"%d", std::abs(mark));
        hw::letter(c, number, x + (mark == -48 ? 3 * u : 0), r.top + 29 * u, 4.8f * u, hw::kDim);
    }
    wchar_t value[24] = L"-~ dB";
    if (held_db_ > -90.0f) std::swprintf(value, 24, L"%.1f dB", held_db_);
    hw::letter(c, value, r.right - 7 * u, r.top + 40 * u, 8 * u, held_db_ > 0 ? red : hw::kText, Align::Right);
}

// 出力が 0dB をちょっとでも超えたら 3 秒点く
void Rack::drawOver(Canvas& c, const Place& at) {
    const float u = at.u;
    const unsigned overs = effect_.history().overs();
    const ULONGLONG now = GetTickCount64();
    if (overs != overs_) {
        overs_ = overs;
        until_ = now + 3000;
    }
    const bool lit = now < until_;
    const float x = at.left + 648 * u, y = at.top + 225 * u;
    const float radius = 6.0f * u;
    if (lampRadius_ != radius || lampLit_ != lit) {
        lamp_ = hw::paintLamp(radius, lit);
        lampRadius_ = radius;
        lampLit_ = lit;
    }
    const float left = x - lamp_.width / 2.0f, top = y - lamp_.height / 2.0f;
    c.image(lamp_.pixels, lamp_.width, lamp_.height, D2D1::RectF(left, top, left + lamp_.width, top + lamp_.height));
    hw::letter(c, L"OVER", x, y + 19 * u, 7.5f * u, lit ? hw::kText : hw::kDim);
}

}  // namespace dropa::fx::blend
