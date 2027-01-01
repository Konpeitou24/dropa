#include "WavReader.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#include "SampleFormat.h"

namespace dropa {

SamplePtr readWav(const std::filesystem::path& file, const std::string& name) {
    constexpr std::uint32_t kMaxData = 256u * 1024u * 1024u;
    std::ifstream in(file, std::ios::binary);
    char riff[12];
    if (!in.read(riff, 12) || std::memcmp(riff, "RIFF", 4) || std::memcmp(riff + 8, "WAVE", 4)) return nullptr;

    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t rate = 0;
    char head[8];
    while (in.read(head, 8)) {
        std::uint32_t size = 0;
        std::memcpy(&size, head + 4, 4);
        if (!std::memcmp(head, "fmt ", 4) && size >= 16 && size <= 1024) {
            std::vector<char> fmt(size);
            if (!in.read(fmt.data(), size)) return nullptr;
            std::memcpy(&format, fmt.data(), 2);
            std::memcpy(&channels, fmt.data() + 2, 2);
            std::memcpy(&rate, fmt.data() + 4, 4);
            std::memcpy(&bits, fmt.data() + 14, 2);
            if (format == 0xfffe && size >= 40) std::memcpy(&format, fmt.data() + 24, 2);  // 拡張形式の中身
            if (size & 1) in.ignore(1);
        } else if (!std::memcmp(head, "data", 4)) {
            const bool whole = format == 1 && (bits == 16 || bits == 24 || bits == 32);
            const bool real = format == 3 && bits == 32;
            if ((!whole && !real) || channels < 1 || channels > 2 || rate < 8000 || rate > 192000) return nullptr;
            if (!size || size > kMaxData) return nullptr;
            std::vector<char> raw(size);
            in.read(raw.data(), size);
            const auto got = static_cast<std::size_t>(in.gcount());  // 途中で切れた分は、あるだけ使う
            const SampleFormat kind = real ? SampleFormat::Float32 : bits == 16 ? SampleFormat::Int16
                                      : bits == 24 ? SampleFormat::Int24 : SampleFormat::Int32;
            const std::size_t count = got / (bits / 8) / channels * channels;
            if (!count) return nullptr;
            Sample sample;
            sample.name = name;
            sample.rate = static_cast<int>(rate);
            sample.channels = channels;
            sample.data.resize(count);
            readSamples(raw.data(), static_cast<int>(count), kind, sample.data.data());
            return std::make_shared<const Sample>(std::move(sample));
        } else {
            in.seekg(static_cast<std::streamoff>(size) + (size & 1), std::ios::cur);
        }
    }
    return nullptr;
}

}  // namespace dropa
