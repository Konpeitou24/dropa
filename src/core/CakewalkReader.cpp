// .cwp の中は [長さ u64][種類 u32][中身] の入れ子。長さは先頭の 12 バイトを含む
#include "CakewalkReader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <utility>

namespace dropa::cakewalk {
namespace {

constexpr std::uint32_t kTempoMap = 0x10120002;
constexpr std::uint32_t kTrack = 0x10030009;
constexpr std::uint32_t kStrip = 0x100b0000;
constexpr std::uint32_t kClip = 0x1010000e;
constexpr std::uint32_t kClipData = 0x10100000;
constexpr std::uintmax_t kMaxFile = 512u * 1024u * 1024u;
constexpr std::size_t kHeader = 12;

using Bytes = std::pair<const unsigned char*, std::size_t>;

template <class T>
T at(Bytes bytes, std::size_t offset) {  // 範囲の外は 0
    T value{};
    if (offset <= bytes.second && sizeof(T) <= bytes.second - offset) std::memcpy(&value, bytes.first + offset, sizeof(T));
    return value;
}

// range の中にある、種類が id のレコードの中身。小さすぎるもの(目次)は捨てる
std::vector<Bytes> records(Bytes range, std::uint32_t id, std::size_t atLeast) {
    std::vector<Bytes> found;
    unsigned char key[4];
    std::memcpy(key, &id, 4);
    const unsigned char* begin = range.first;
    const unsigned char* end = begin + range.second;
    for (const unsigned char* p = begin;;) {
        p = std::search(p, end, key, key + 4);
        if (p == end) break;
        const auto here = static_cast<std::size_t>(p - begin);
        ++p;
        if (here < 8) continue;
        const auto length = at<std::uint64_t>(range, here - 8);
        if (length < kHeader + atLeast || length > range.second - (here - 8)) continue;
        const auto size = static_cast<std::size_t>(length) - kHeader;
        found.push_back({begin + here + 4, size});
        p = begin + here + 4 + size;  // 中に同じ種類は入らない
    }
    return found;
}

// トラックの名前: 目印の後に、長さと終端つきの UTF-8
std::string trackName(Bytes track) {
    static const unsigned char mark[] = {0x0b, 0x00, 0x0b, 0x10, 0x01};
    const unsigned char* end = track.first + track.second;
    const unsigned char* p = std::search(track.first, end, mark, mark + sizeof(mark));
    while (p != end) {
        const auto offset = static_cast<std::size_t>(p - track.first) + sizeof(mark);
        const auto length = at<std::uint32_t>(track, offset);
        if (length > 1 && length <= 256 && offset + 4 + length <= track.second && track.first[offset + 4 + length - 1] == 0) {
            return std::string(reinterpret_cast<const char*>(track.first + offset + 4), length - 1);
        }
        p = std::search(p + 1, end, mark, mark + sizeof(mark));
    }
    return {};
}

// クリップの中のノート。並びは 01 FF FF FF FF [個数] の後に、17 バイトおき
// origin はノートの時刻の起点。見えるのはそこから trim だけ後の clipLength 分で、起点より前には詰めない
void readNotes(Bytes data, long long origin, long long trim, long long clipLength, int velocity, Track& track) {
    static const unsigned char mark[] = {0x01, 0xff, 0xff, 0xff, 0xff};
    constexpr std::size_t kStride = 17, kFields = 13, kGap = 6;
    const unsigned char* end = data.first + data.second;
    for (const unsigned char* p = data.first;;) {
        p = std::search(p, end, mark, mark + sizeof(mark));
        if (p == end) return;
        const auto head = static_cast<std::size_t>(p - data.first) + sizeof(mark);
        ++p;
        const std::size_t count = at<std::uint32_t>(data, head), first = head + kGap;
        if (!count || count > 100000 || first + (count - 1) * kStride + kFields > data.second) continue;
        bool notes = true;
        for (std::size_t i = 0; i < count && notes; ++i) notes = at<std::uint16_t>(data, first + i * kStride + 4) == 0xffff;
        if (!notes) continue;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t o = first + i * kStride;
            const long long time = at<std::int32_t>(data, o);  // 起点から。見える範囲の外は切り詰めで隠れた音
            const long long length = at<std::uint32_t>(data, o + 9);
            const int status = data.first[o + 6], pitch = data.first[o + 7], strength = data.first[o + 8];
            if ((status & 0xf0) != 0x90 || pitch > 127 || !strength || length <= 0) continue;
            const bool shown = time >= trim && time < trim + clipLength;
            if (origin + time < 0) continue;  // 曲の頭より前は置けない
            (shown ? track.notes : track.hidden)
                .push_back({origin + time, shown ? std::min(length, trim + clipLength - time) : length, pitch,
                            std::clamp(strength + velocity, 1, 127)});
        }
        return;
    }
}

// 録音のクリップ: [名前の長さ u8][名前] u32 1、始まりの秒、u32 1、長さの秒
bool readAudio(Bytes data, long long clipStart, Track& track) {
    for (std::size_t i = 0; i < data.second; ++i) {
        const std::size_t length = data.first[i];
        const std::size_t after = i + 1 + length;
        if (length < 1 || after + 24 > data.second) continue;
        if (at<std::uint32_t>(data, after) != 1 || at<std::uint32_t>(data, after + 12) != 1) continue;
        const std::string name(reinterpret_cast<const char*>(data.first + i + 1), length);
        if (std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == '/' || c == '\\' || c == ':'; })) continue;
        const double offset = at<double>(data, after + 4), seconds = at<double>(data, after + 16);
        if (!(seconds > 0.001 && seconds < 36000.0) || !std::isfinite(offset)) continue;
        track.clips.push_back({clipStart, std::clamp(offset, 0.0, 36000.0), seconds, name});
        return true;
    }
    return false;
}

// 同じ所に重ねた同じ音は1つにする。重なる同じ高さは、後の音の頭で切る
void tidy(std::vector<MidiNote>& notes) {
    std::sort(notes.begin(), notes.end(), [](const MidiNote& a, const MidiNote& b) {
        return a.start != b.start ? a.start < b.start : a.pitch != b.pitch ? a.pitch < b.pitch : a.length > b.length;
    });
    std::vector<MidiNote> out;
    std::map<int, std::size_t> last;
    for (const MidiNote& note : notes) {
        const auto before = last.find(note.pitch);
        if (before != last.end()) {
            MidiNote& held = out[before->second];
            if (held.start == note.start) continue;
            held.length = std::min(held.length, note.start - held.start);
        }
        last[note.pitch] = out.size();
        out.push_back(note);
    }
    notes = std::move(out);
}

Track readTrack(Bytes bytes) {
    Track track;
    track.name = trackName(bytes);
    const auto strip = records(bytes, kStrip, 28);
    // トラックごとの打鍵の強さの足し引き
    const int velocity = strip.empty() ? 0 : std::clamp(at<std::int32_t>(strip.front(), 24), -127, 127);
    for (const Bytes& clip : records(bytes, kClip, 64)) {
        const auto data = records(clip, kClipData, 0x26);
        if (data.empty()) continue;
        const long long start = at<std::uint32_t>(data.front(), 0x0a);
        if (readAudio(data.front(), start, track)) continue;
        const long long trim = at<std::int32_t>(data.front(), 0x16);  // 頭を削った長さ
        readNotes(data.front(), start, trim, at<std::uint32_t>(data.front(), 0x22), velocity, track);
    }
    tidy(track.notes);
    tidy(track.hidden);
    std::set<std::pair<long long, int>> heard;
    for (const MidiNote& note : track.notes) heard.insert({note.start, note.pitch});
    auto& hidden = track.hidden;
    hidden.erase(std::remove_if(hidden.begin(), hidden.end(),
                                [&](const MidiNote& note) { return heard.count({note.start, note.pitch}) > 0; }),
                 hidden.end());
    return track;
}

}  // namespace

std::optional<Song> parse(const unsigned char* data, std::size_t size) {
    static const char magic[] = "Cakewalk";
    const Bytes all{data, size};
    const unsigned char* head = data + std::min<std::size_t>(size, 64);
    if (std::search(data, head, magic, magic + 8) == head) return std::nullopt;

    Song song;
    // テンポの表: 個数、テンポの100倍、位置。最初の1つを使う
    for (const Bytes& tempo : records(all, kTempoMap, 12)) {
        const double bpm = at<std::uint32_t>(tempo, 4) / 100.0;
        if (at<std::uint32_t>(tempo, 0) && bpm >= 8.0 && bpm <= 1000.0) song.bpm = bpm;
    }
    for (const Bytes& record : records(all, kTrack, 21)) {
        Track track = readTrack(record);
        if (!track.notes.empty() || !track.clips.empty() || !track.hidden.empty()) song.tracks.push_back(std::move(track));
    }
    if (song.tracks.empty()) return std::nullopt;
    return song;
}

std::optional<Song> read(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error || size < 64 || size > kMaxFile) return std::nullopt;
    std::vector<unsigned char> data(static_cast<std::size_t>(size));
    std::ifstream in(file, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) return std::nullopt;
    return parse(data.data(), data.size());
}

}  // namespace dropa::cakewalk
