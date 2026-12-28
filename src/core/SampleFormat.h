#pragma once
// 中で作る音(float)を、出力先の形式に書き直す
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace dropa {

// Int32LowNN は、32bit の入れ物の下 NN bit に入れる形式(ASIO)。Int24in32 は上に詰める形式(WASAPI)
enum class SampleFormat { Float32, Float64, Int16, Int24, Int32, Int24in32, Int32Low16, Int32Low18, Int32Low20, Int32Low24 };

inline int bytesOf(SampleFormat format) {
    switch (format) {
        case SampleFormat::Float64: return 8;
        case SampleFormat::Int16: return 2;
        case SampleFormat::Int24: return 3;
        default: return 4;
    }
}

// source は sourceStride 個ごと、target は targetStride サンプルごとに並ぶ。-1〜1 を超えた分は切る
inline void writeSamples(const float* source, int sourceStride, void* target, int targetStride, int frames,
                         SampleFormat format) {
    auto* out = static_cast<std::uint8_t*>(target);
    const int width = bytesOf(format), step = width * targetStride;
    const auto integer = [](float value, int bits) {
        const double top = static_cast<double>((std::int64_t{1} << (bits - 1)) - 1);
        return static_cast<std::int32_t>(std::clamp(static_cast<double>(value), -1.0, 1.0) * top);
    };
    for (int i = 0; i < frames; ++i, out += step, source += sourceStride) {
        std::int32_t whole = 0;
        switch (format) {
            case SampleFormat::Float32: std::memcpy(out, source, 4); continue;
            case SampleFormat::Float64: {
                const double wide = *source;
                std::memcpy(out, &wide, 8);
                continue;
            }
            case SampleFormat::Int16: whole = integer(*source, 16); break;
            case SampleFormat::Int24: whole = integer(*source, 24); break;
            case SampleFormat::Int32: whole = integer(*source, 32); break;
            case SampleFormat::Int24in32:
                whole = static_cast<std::int32_t>(static_cast<std::uint32_t>(integer(*source, 24)) << 8);
                break;
            case SampleFormat::Int32Low16: whole = integer(*source, 16); break;
            case SampleFormat::Int32Low18: whole = integer(*source, 18); break;
            case SampleFormat::Int32Low20: whole = integer(*source, 20); break;
            case SampleFormat::Int32Low24: whole = integer(*source, 24); break;
        }
        std::memcpy(out, &whole, static_cast<std::size_t>(width));  // Windows は下の位から並ぶ
    }
}

}  // namespace dropa
