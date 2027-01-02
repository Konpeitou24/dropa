#pragma once
// 形を選ぶメニュー。名前の一覧を縦に出し、カットは横に切れ方を開く
#include <string>
#include <vector>

#include "EqLayout.h"

namespace dropa::fx::eq {

// 浮いて見える板。下に薄い影を重ねる
inline void shadow(Canvas& c, const D2D1_RECT_F& r, float radius, float u) {
    for (int i = 4; i >= 1; --i) {
        const float by = i * 2.5f * u;
        c.fill(D2D1::RectF(r.left - by, r.top - by + 4 * u, r.right + by, r.bottom + by + 4 * u), Color{0x000000, 0.09f}, radius + by);
    }
    c.fill(D2D1::RectF(r.left - u, r.top - u, r.right + u, r.bottom + u), Color{0x3b4454}, radius + u);
    c.fill(r, kCard, radius);
}

// 形を線の絵で示す。カットは切れ方ごとに角度を変える
inline void drawShape(Canvas& c, const D2D1_RECT_F& r, int type, int slope, Color color, float u) {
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
    const int shape = isCut(type) ? 4 + slope : type == kNotch ? 3 : type;
    const bool mirrored = type == kHighCut;
    const float left = (r.left + r.right) / 2 - 12 * u, top = (r.top + r.bottom) / 2 - 8 * u;
    const auto at = [&](int i) {
        const float x = shapes[shape][i * 2];
        return D2D1::Point2F(left + (mirrored ? 24 - x : x) * u, top + shapes[shape][i * 2 + 1] * u);
    };
    // 角の鋭い絵は、つなぎ目がはみ出さないように1本ずつ引く
    for (int i = 1; i < 7; ++i) c.line(at(i - 1).x, at(i - 1).y, at(i).x, at(i).y, color, 1.7f * u);
}

class Menu {
public:
    static constexpr int kRows = 6, kDelete = 6;  // 6番目は削除。点の上で開いた時だけ
    struct Pick {
        int type = -1, slope = kAnalog;
        bool remove = false;
    };

    bool shown() const { return open_; }
    void close() { open_ = false; }
    void open(float x, float y, bool existing) {
        open_ = true;
        existing_ = existing;
        x_ = x;
        y_ = y;
        sub_ = hover_ = subHover_ = -1;
    }
    float x() const { return x_; }
    float y() const { return y_; }

    D2D1_RECT_F panel(const Layout& at) const {
        const float u = at.unit, w = 156 * u, h = (kRows * 28 + (existing_ ? 37 : 0) + 12) * u;
        const float left = (std::max)(at.screen.left + 6 * u, (std::min)(at.graph.right - w - 6 * u, x_ + 4 * u));
        const float top = (std::max)(at.graph.top + 6 * u, (std::min)(at.graph.bottom - h - 6 * u, y_ + 4 * u));
        return box(left, top, w, h);
    }
    D2D1_RECT_F row(const Layout& at, int i) const {
        const D2D1_RECT_F p = panel(at);
        return box(p.left + 6 * at.unit, p.top + (6 + 28 * i + (i == kDelete ? 9 : 0)) * at.unit, p.right - p.left - 12 * at.unit,
                   28 * at.unit);
    }
    // 切れ方の一覧。右に入らない時は左に出す
    D2D1_RECT_F side(const Layout& at) const {
        const float u = at.unit, w = 156 * u, h = (kSlopes * 28 + 12) * u;
        const D2D1_RECT_F p = panel(at), r = row(at, sub_ < 0 ? 4 : sub_);
        const float left = p.right + 5 * u + w <= at.graph.right ? p.right + 5 * u : p.left - 5 * u - w;
        const float top = (std::min)(at.graph.bottom - h - 6 * u, r.top - 6 * u);
        return box(left, top, w, h);
    }
    D2D1_RECT_F sideRow(const Layout& at, int i) const {
        const D2D1_RECT_F s = side(at);
        return box(s.left + 6 * at.unit, s.top + (6 + 28 * i) * at.unit, s.right - s.left - 12 * at.unit, 28 * at.unit);
    }

    bool covers(const Layout& at, float x, float y) const {
        return open_ && (inside(panel(at), x, y) || (sub_ >= 0 && inside(side(at), x, y)));
    }
    void hover(const Layout& at, float x, float y) {
        if (!open_) return;
        hover_ = subHover_ = -1;
        if (sub_ >= 0 && inside(side(at), x, y)) {
            for (int i = 0; i < kSlopes; ++i)
                if (inside(sideRow(at, i), x, y)) subHover_ = i;
            return;
        }
        for (int i = 0; i < count(); ++i)
            if (inside(row(at, i), x, y)) hover_ = i;
        if (hover_ >= 0) sub_ = hover_ == 4 || hover_ == 5 ? hover_ : -1;
    }
    // 左クリック。何か選んだか、外を押したら閉じる
    Pick click(const Layout& at, float x, float y) {
        Pick out;
        if (sub_ >= 0 && inside(side(at), x, y)) {
            for (int i = 0; i < kSlopes; ++i) {
                if (!inside(sideRow(at, i), x, y)) continue;
                out.type = sub_ == 4 ? kLowCut : kHighCut;
                out.slope = i;
                open_ = false;
            }
            return out;
        }
        for (int i = 0; i < count(); ++i) {
            if (!inside(row(at, i), x, y)) continue;
            if (i == 4 || i == 5) {
                sub_ = i;
                return out;
            }
            open_ = false;
            if (i == kDelete) out.remove = true;
            else out.type = typeAt(i);
            return out;
        }
        if (!inside(panel(at), x, y)) open_ = false;
        return out;
    }

    // type と slope は今の点の形(新しく作る時は -1)
    void draw(Canvas& c, const Layout& at, int type, int slope, Color accent) const {
        if (!open_) return;
        const float u = at.unit;
        static const wchar_t* names[kDelete + 1] = {L"Bell", L"Low Shelf", L"High Shelf", L"Notch", L"Low Cut", L"High Cut", L"Delete"};
        shadow(c, panel(at), 10 * u, u);
        for (int i = 0; i < count(); ++i) {
            const D2D1_RECT_F r = row(at, i);
            const bool chosen = i < kDelete && typeAt(i) == type;
            const bool lit = hover_ == i || sub_ == i;
            if (lit) c.fill(r, i == kDelete ? Color{kOver.rgb, 0.2f} : kPressed, 6 * u);
            const Color color = i == kDelete ? kOver : chosen ? accent : kText;
            const D2D1_RECT_F icon = D2D1::RectF(r.left + 4 * u, r.top, r.left + 36 * u, r.bottom);
            const float mx = (icon.left + icon.right) / 2, my = (r.top + r.bottom) / 2;
            if (i == kDelete) {
                c.line(r.left, r.top - 5 * u, r.right, r.top - 5 * u, Color{kWhite.rgb, 0.1f}, 1.0f);
                c.line(mx - 5 * u, my - 5 * u, mx + 5 * u, my + 5 * u, color, 1.7f * u);
                c.line(mx - 5 * u, my + 5 * u, mx + 5 * u, my - 5 * u, color, 1.7f * u);
            } else {
                drawShape(c, icon, typeAt(i), kDb24, color, u);
            }
            c.text(names[i], D2D1::RectF(r.left + 44 * u, r.top, r.right, r.bottom), 12.5f * u, color, Align::Left);
            if (i == 4 || i == 5) {  // 横に開く印
                c.line(r.right - 12 * u, my - 4 * u, r.right - 8 * u, my, kDim, 1.6f * u);
                c.line(r.right - 8 * u, my, r.right - 12 * u, my + 4 * u, kDim, 1.6f * u);
            }
        }
        if (sub_ < 0) return;
        static const wchar_t* slopes[kSlopes] = {L"Analog", L"12 dB/oct", L"24 dB/oct", L"48 dB/oct", L"Brickwall"};
        const int cut = sub_ == 4 ? kLowCut : kHighCut;
        shadow(c, side(at), 10 * u, u);
        for (int i = 0; i < kSlopes; ++i) {
            const D2D1_RECT_F r = sideRow(at, i);
            const bool chosen = type == cut && slope == i;
            if (subHover_ == i) c.fill(r, kPressed, 6 * u);
            const Color color = chosen ? accent : kText;
            drawShape(c, D2D1::RectF(r.left + 4 * u, r.top, r.left + 36 * u, r.bottom), cut, i, color, u);
            c.text(slopes[i], D2D1::RectF(r.left + 44 * u, r.top, r.right, r.bottom), 12.5f * u, color, Align::Left);
        }
    }

private:
    static int typeAt(int row) { return row < 3 ? row : row == 3 ? kNotch : row == 4 ? kLowCut : kHighCut; }
    int count() const { return existing_ ? kRows + 1 : kRows; }

    bool open_ = false, existing_ = false;
    float x_ = 0.0f, y_ = 0.0f;
    int sub_ = -1, hover_ = -1, subHover_ = -1;
};

}  // namespace dropa::fx::eq
