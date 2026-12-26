#pragma once
#include <cstring>
#include <string>
#include <vector>

// 画面との間で音の生データを文字にして運ぶ
namespace dropa {

inline constexpr char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

inline std::string encodeBase64(const unsigned char* data, std::size_t size) {
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (std::size_t i = 0; i < size; i += 3) {
        const unsigned value = data[i] << 16 | (i + 1 < size ? data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += kBase64[value >> 18 & 63];
        out += kBase64[value >> 12 & 63];
        out += i + 1 < size ? kBase64[value >> 6 & 63] : '=';
        out += i + 2 < size ? kBase64[value & 63] : '=';
    }
    return out;
}

inline std::vector<unsigned char> decodeBase64(const std::string& text) {
    std::vector<unsigned char> out;
    out.reserve(text.size() / 4 * 3);
    unsigned value = 0;
    int bits = 0;
    for (const char c : text) {
        const char* found = c == '\0' ? nullptr : std::strchr(kBase64, c);
        if (!found) break;
        value = (value << 6 | static_cast<unsigned>(found - kBase64)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) out.push_back(static_cast<unsigned char>(value >> (bits -= 8)));
    }
    return out;
}

}  // namespace dropa
