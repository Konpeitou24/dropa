#pragma once
// 面の印字。ロゴと同じ線の字を、どの環境でも同じ形で描く
#include <algorithm>
#include <cstring>

#include "../common/Canvas.h"

namespace dropa::fx::comp76 {

// 横 8、縦 12 の升目の点を2桁(x y、16進)で並べる。| は線の切れ目
inline const char* glyph(wchar_t c) {
    static const char* const letters[26] = {
        "0c 40 8c|28 68", "0c 00 50 71 72 74 56 06|56 77 89 8a 7b 5c 0c", "82 71 50 30 11 03 09 1b 3c 5c 7b 8a",
        "00 40 62 74 78 6a 4c 0c 00", "80 00 0c 8c|06 66", "80 00 0c|06 66",
        "82 71 50 30 11 03 09 1b 3c 5c 7b 89 86 46", "00 0c|80 8c|06 86", "00 0c", "60 69 5b 4c 2c 1b 09",
        "00 0c|80 08|35 8c", "00 0c 7c", "0c 00 47 80 8c", "0c 00 8c 80", "30 50 71 83 89 7b 5c 3c 1b 09 03 11 30",
        "0c 00 50 71 83 84 75 56 06", "30 50 71 83 89 7b 5c 3c 1b 09 03 11 30|59 8c",
        "0c 00 50 71 83 84 75 56 06|46 8c", "82 71 50 30 11 02 04 15 36 56 77 88 8a 7b 5c 3c 1b 0a",
        "00 80|40 4c", "00 09 1b 3c 5c 7b 89 80", "00 4c 80", "00 2c 44 6c 80", "00 8c|80 0c", "00 46 80|46 4c",
        "00 80 0c 8c"};
    static const char* const digits[10] = {"30 50 71 83 89 7b 5c 3c 1b 09 03 11 30", "13 40 4c",
        "02 11 30 50 71 82 84 75 0c 8c", "01 20 50 71 82 84 75 56 36|56 77 88 8a 7b 5c 2c 0b", "6c 60 08 88",
        "70 10 05 35 55 77 88 8a 7b 5c 2c 0b", "71 50 40 21 03 09 1b 3c 5c 7b 89 87 75 55 35 17 08", "00 80 3c",
        "30 50 71 82 83 74 56 36 14 03 02 11 30|36 17 09 0a 1b 3c 5c 7b 8a 89 77 56",
        "84 75 56 36 14 03 02 11 30 50 71 83 89 7b 5c 3c 1b"};
    if (c >= L'A' && c <= L'Z') return letters[c - L'A'];
    if (c >= L'0' && c <= L'9') return digits[c - L'0'];
    if (c == L'-') return "16 76";
    if (c == L'+') return "16 76|43 49";
    if (c == L'.') return "0b 0c";
    if (c == L'd') return "80 8c|87 66 36 17 08 0a 1b 3c 6c 8a";
    if (c == L'~') return "06 14 34 46 58 78 86 74 54 46 38 18 06";  // 無限大
    return "";
}

// (x, y) は align に応じた左端・中央・右端と、字の高さの真ん中。tall は字の高さ
inline void letter(Canvas& c, const wchar_t* text, float x, float y, float tall, Color color, Align align = Align::Center,
                   float weight = 1.0f) {
    const float unit = tall / 12.0f;
    const auto advance = [unit](wchar_t ch) {
        return (ch == L'I' || ch == L'.' ? 3.6f : ch == L' ' ? 6.0f : 11.6f) * unit;
    };
    float width = 0;
    for (const wchar_t* p = text; *p; ++p) width += advance(*p);
    width -= 3.6f * unit;
    float pen = align == Align::Left ? x : align == Align::Right ? x - width : x - width / 2;
    const float top = y - tall / 2;
    for (const wchar_t* p = text; *p; ++p) {
        const auto digit = [](char d) { return d <= '9' ? d - '0' : d - 'a' + 10; };
        D2D1_POINT_2F last{};
        bool joined = false;
        // 角で線がはみ出さないように、1本ずつ丸い端の線で引く
        for (const char* s = glyph(*p); *s;) {
            if (*s == ' ') {
                ++s;
            } else if (*s == '|') {
                joined = false;
                ++s;
            } else {
                const D2D1_POINT_2F next = D2D1::Point2F(pen + digit(s[0]) * unit, top + digit(s[1]) * unit);
                if (joined) c.line(last.x, last.y, next.x, next.y, color, (std::max)(weight * tall * 0.15f, 1.15f));
                last = next;
                joined = true;
                s += 2;
            }
        }
        pen += advance(*p);
    }
}

}  // namespace dropa::fx::comp76
