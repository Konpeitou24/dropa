// WAV: 16/24 ビット整数か 32 ビット浮動小数。大きさは閉じる時に頭へ書き戻す
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

#include "AudioWriter.h"

namespace dropa {
namespace {

class WavWriter : public IAudioWriter {
public:
    WavWriter(const std::filesystem::path& file, int bytes, bool real, int rate)
        : out_(file, std::ios::binary | std::ios::trunc), bytes_(bytes), real_(real) {
        text("RIFF"), number(0, 4), text("WAVE");
        text("fmt "), number(16, 4);
        number(real ? 3 : 1, 2), number(2, 2), number(rate, 4);
        number(static_cast<std::uint32_t>(rate) * 2 * bytes, 4), number(2 * bytes, 2), number(8 * bytes, 2);
        text("data"), number(0, 4);
    }
    bool opened() const { return out_.good(); }

    bool write(const float* stereo, int frames) override {
        buffer_.clear();
        for (int i = 0; i < frames * 2; ++i) put(stereo[i]);
        written_ += buffer_.size();
        out_.write(buffer_.data(), static_cast<std::streamsize>(buffer_.size()));
        return out_.good() && written_ < 0xFFFF0000ull;  // WAV の大きさの限界
    }

    bool close() override {
        out_.seekp(4), number(static_cast<std::uint32_t>(36 + written_), 4);
        out_.seekp(40), number(static_cast<std::uint32_t>(written_), 4);
        out_.close();
        return !out_.fail();
    }

private:
    void text(const char* id) { out_.write(id, 4); }
    void number(std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out_.put(static_cast<char>(value >> (8 * i) & 0xFF));
    }
    float noise() {  // -0.5〜0.5
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<float>(seed_ >> 8) / 16777216.0f - 0.5f;
    }
    void put(float sample) {
        std::uint32_t bits = 0;
        if (real_) {
            static_assert(sizeof(float) == 4);
            const auto* raw = reinterpret_cast<const char*>(&sample);
            buffer_.insert(buffer_.end(), raw, raw + 4);
            return;
        }
        const double top = bytes_ == 2 ? 32767.0 : 8388607.0;
        double value = std::clamp(static_cast<double>(sample), -1.0, 1.0) * top;
        // 16 ビットは、小さな音の歪みを防ぐためにごく小さな雑音を混ぜる(無音はそのまま)
        if (bytes_ == 2 && sample != 0.0f) value += noise() + noise();
        bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(std::clamp(value, -top, top))));
        for (int i = 0; i < bytes_; ++i) buffer_.push_back(static_cast<char>(bits >> (8 * i) & 0xFF));
    }

    std::ofstream out_;
    int bytes_;
    bool real_;
    std::uint32_t seed_ = 1;
    std::uint64_t written_ = 0;
    std::vector<char> buffer_;
};

}  // namespace

std::unique_ptr<IAudioWriter> openWav(const std::filesystem::path& file, const std::string& format, int rate) {
    const int bytes = format == "wav16" ? 2 : format == "wav24" ? 3 : format == "wav32f" ? 4 : 0;
    if (!bytes) return nullptr;
    auto writer = std::make_unique<WavWriter>(file, bytes, bytes == 4, rate);
    if (!writer->opened()) return nullptr;
    return writer;
}

}  // namespace dropa
