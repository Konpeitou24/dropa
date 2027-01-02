#include "MidiFile.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>

namespace dropa::midi {
namespace {

constexpr int kTicks = 960;  // 1拍の刻み
constexpr std::size_t kMaxFile = 16u << 20;
constexpr std::size_t kMaxNotes = 200000;

void put(std::string& out, std::uint32_t value, int bytes) {
    while (bytes--) out += static_cast<char>((value >> (bytes * 8)) & 0xff);
}

void putVariable(std::string& out, std::uint32_t value) {
    for (int shift = 21; shift > 0; shift -= 7) {
        if (value >> shift) out += static_cast<char>(((value >> shift) & 0x7f) | 0x80);
    }
    out += static_cast<char>(value & 0x7f);
}

void chunk(std::string& out, const std::string& body) {
    out += "MTrk";
    put(out, static_cast<std::uint32_t>(body.size()), 4);
    out += body;
}

std::string partBody(const Part& part) {
    struct Event {
        std::uint32_t tick;
        int on, pitch, velocity;
    };
    std::vector<Event> events;
    for (const Note& note : part.notes) {
        const auto start = static_cast<std::uint32_t>(std::llround(std::max(0.0, note.start) * kTicks));
        const auto length = static_cast<std::uint32_t>(std::max(1LL, std::llround(note.length * kTicks)));
        const int pitch = std::clamp(note.pitch, 0, 127);
        events.push_back({start, 1, pitch, std::clamp(note.velocity, 1, 127)});
        events.push_back({start + length, 0, pitch, 0});
    }
    // 同じ時刻では、先に離してから押す
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.on < b.on;
    });
    std::string body;
    if (!part.name.empty()) {
        body += std::string("\x00\xff\x03", 3);
        putVariable(body, static_cast<std::uint32_t>(part.name.size()));
        body += part.name;
    }
    std::uint32_t last = 0;
    const int channel = part.drum ? 9 : 0;
    for (const Event& event : events) {
        putVariable(body, event.tick - last);
        last = event.tick;
        body += static_cast<char>((event.on ? 0x90 : 0x80) | channel);
        body += static_cast<char>(event.pitch);
        body += static_cast<char>(event.velocity);
    }
    body += std::string("\x00\xff\x2f\x00", 4);
    return body;
}

struct Reader {
    const std::string& data;
    std::size_t at, end;
    int byte() { return at < end ? static_cast<unsigned char>(data[at++]) : -1; }
    std::uint32_t number(int bytes) {
        std::uint32_t value = 0;
        while (bytes--) value = (value << 8) | static_cast<std::uint32_t>(std::max(0, byte()));
        return value;
    }
    std::uint32_t variable() {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const int b = byte();
            if (b < 0) break;
            value = (value << 7) | static_cast<std::uint32_t>(b & 0x7f);
            if (!(b & 0x80)) break;
        }
        return value;
    }
};

Part readPart(Reader in, double division, std::size_t& total) {
    Part part;
    std::map<int, std::vector<std::pair<double, int>>> held;  // チャンネルと高さ → 押した位置と強さ
    double tick = 0.0;
    int status = 0;
    while (in.at < in.end && total < kMaxNotes) {
        tick += in.variable();
        int first = in.byte();
        if (first < 0) break;
        if (first == 0xff || first == 0xf0 || first == 0xf7) {
            const int kind = first == 0xff ? in.byte() : -1;
            const std::size_t length = std::min<std::size_t>(in.variable(), in.end - in.at);
            if (kind == 0x03) part.name = in.data.substr(in.at, length);
            in.at += length;
            if (kind == 0x2f) break;
            status = 0;
            continue;
        }
        if (first & 0x80) {
            status = first;
            first = in.byte();
        }
        const int type = status & 0xf0;
        if (type < 0x80 || first < 0) break;
        if (type == 0xc0 || type == 0xd0) continue;
        const int second = in.byte();
        if (second < 0) break;
        if (type != 0x80 && type != 0x90) continue;
        auto& stack = held[(status & 0x0f) * 128 + (first & 0x7f)];
        if (type == 0x90 && second) {
            stack.emplace_back(tick, second);
        } else if (!stack.empty()) {
            const auto [start, velocity] = stack.front();
            stack.erase(stack.begin());
            if (tick <= start) continue;
            if ((status & 0x0f) == 9) part.drum = true;
            part.notes.push_back({first & 0x7f, start / division, (tick - start) / division, 0, std::clamp(velocity, 1, 127)});
            ++total;
        }
    }
    std::stable_sort(part.notes.begin(), part.notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    return part;
}

}  // namespace

std::string write(double bpm, const std::vector<Part>& parts) {
    std::string out = "MThd";
    put(out, 6, 4);
    put(out, 1, 2);
    put(out, static_cast<std::uint32_t>(parts.size() + 1), 2);
    put(out, kTicks, 2);
    std::string tempo("\x00\xff\x51\x03", 4);
    put(tempo, static_cast<std::uint32_t>(std::llround(60000000.0 / std::clamp(bpm, kMinBpm, kMaxBpm))), 3);
    tempo += std::string("\x00\xff\x2f\x00", 4);
    chunk(out, tempo);
    for (const Part& part : parts) chunk(out, partBody(part));
    return out;
}

bool save(const std::filesystem::path& file, double bpm, const std::vector<Part>& parts) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    const std::string data = write(bpm, parts);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    return static_cast<bool>(out);
}

std::optional<std::vector<Part>> parse(const std::string& data) {
    if (data.size() < 14 || data.compare(0, 4, "MThd") != 0) return std::nullopt;
    Reader head{data, 4, data.size()};
    const std::size_t headLength = head.number(4);
    head.number(2);
    head.number(2);
    const std::uint32_t division = head.number(2);
    if (!division || (division & 0x8000) || headLength > data.size()) return std::nullopt;  // 秒刻みは扱わない
    std::vector<Part> parts;
    std::size_t at = 8 + headLength, total = 0;
    bool first = true;
    while (at + 8 <= data.size()) {
        Reader in{data, at + 4, data.size()};
        const std::size_t length = in.number(4);
        const std::size_t end = length > data.size() - in.at ? data.size() : in.at + length;
        if (data.compare(at, 4, "MTrk") == 0) {
            Part part = readPart({data, in.at, end}, division, total);
            if (!first || !part.notes.empty()) parts.push_back(std::move(part));
            first = false;
        }
        at = end;
    }
    if (!total) return std::nullopt;
    return parts;
}

std::optional<std::vector<Part>> load(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error || size > kMaxFile) return std::nullopt;
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    return parse(std::string(std::istreambuf_iterator<char>(in), {}));
}

}  // namespace dropa::midi
