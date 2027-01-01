#pragma once
// Cakewalk の取り込み。曲は、この中で組み立てた作り物を使う
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../src/core/CakewalkImport.h"
#include "../src/core/CakewalkReader.h"

namespace cakewalk_test {

using Bytes = std::vector<unsigned char>;

template <class T>
void put(Bytes& out, T value) {
    unsigned char raw[sizeof(T)];
    std::memcpy(raw, &value, sizeof(T));
    out.insert(out.end(), raw, raw + sizeof(T));
}
inline void text(Bytes& out, const std::string& value) { out.insert(out.end(), value.begin(), value.end()); }
inline void join(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }

inline Bytes record(std::uint32_t id, const Bytes& body) {
    Bytes out;
    put<std::uint64_t>(out, body.size() + 12);
    put(out, id);
    join(out, body);
    return out;
}

struct Note { std::int32_t time; int pitch, velocity; std::uint32_t length; };

inline Bytes clip(std::uint32_t start, std::uint32_t length, const Bytes& extra, std::int32_t trim = 0) {
    Bytes data(0x26, 0);
    std::memcpy(data.data() + 0x0a, &start, 4);
    std::memcpy(data.data() + 0x16, &trim, 4);
    std::memcpy(data.data() + 0x22, &length, 4);
    join(data, extra);
    Bytes body(64, 0);
    join(body, record(0x10100000, data));
    return record(0x1010000e, body);
}

inline Bytes notes(const std::vector<Note>& list) {
    Bytes out{0x01, 0xff, 0xff, 0xff, 0xff};
    put<std::uint32_t>(out, static_cast<std::uint32_t>(list.size()));
    put<std::uint16_t>(out, 0);
    for (const Note& note : list) {
        put(out, note.time);
        put<std::uint16_t>(out, 0xffff);
        out.push_back(0x90);
        out.push_back(static_cast<unsigned char>(note.pitch));
        out.push_back(static_cast<unsigned char>(note.velocity));
        put(out, note.length);
        put<std::uint32_t>(out, 0);
    }
    return out;
}

inline Bytes audio(const std::string& name, double seconds) {
    Bytes out{static_cast<unsigned char>(name.size())};
    text(out, name);
    put<std::uint32_t>(out, 1);
    put(out, 0.0);
    put<std::uint32_t>(out, 1);
    put(out, seconds);
    return out;
}

inline Bytes track(const std::string& name, int velocity, const std::vector<Bytes>& clips) {
    Bytes body{0x0b, 0x00, 0x0b, 0x10, 0x01};
    put<std::uint32_t>(body, static_cast<std::uint32_t>(name.size() + 1));
    text(body, name);
    body.push_back(0);
    Bytes strip(73, 0);
    std::memcpy(strip.data() + 24, &velocity, 4);
    join(body, record(0x100b0000, strip));
    for (const Bytes& one : clips) join(body, one);
    return record(0x10030009, body);
}

inline Bytes song() {
    Bytes out;
    text(out, "....Cakewalk_SONAR....");
    Bytes tempo;
    put<std::uint32_t>(tempo, 1);
    put<std::uint32_t>(tempo, 16000);
    put<std::uint32_t>(tempo, 0);
    join(out, record(0x10120002, tempo));
    // 前後にはみ出た音は、切り詰めで隠れた分
    join(out, record(0, {}));
    join(out, track("piano", -20, {clip(960, 3840, notes({{0, 60, 100, 960}, {960, 62, 10, 9600}, {-960, 64, 100, 100}, {3840, 65, 100, 100}})),
                                   clip(960, 3840, notes({{0, 60, 100, 960}})),
                                   // 頭を 1 拍削ったクリップ
                                   clip(7680, 960, notes({{0, 65, 100, 960}, {960, 67, 100, 4800}}), 960)}));
    join(out, track("MT-PowerDrumKit 1", 0, {clip(0, 960, notes({{0, 42, 100, 100}, {0, 62, 100, 100}, {480, 57, 100, 100}}))}));
    join(out, track("vocal", 0, {clip(1920, 0, audio("take 1", 0.5)), clip(9600, 0, audio("gone", 1.0))}));
    join(out, track("empty", 0, {}));
    return out;
}

inline void write(const std::filesystem::path& file, const Bytes& bytes) {
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

inline Bytes wav(int rate, int frames) {
    Bytes out;
    text(out, "RIFF");
    put<std::uint32_t>(out, 36 + frames * 2);
    text(out, "WAVEfmt ");
    put<std::uint32_t>(out, 16);
    put<std::uint16_t>(out, 1);
    put<std::uint16_t>(out, 1);
    put<std::uint32_t>(out, rate);
    put<std::uint32_t>(out, rate * 2);
    put<std::uint16_t>(out, 2);
    put<std::uint16_t>(out, 16);
    text(out, "data");
    put<std::uint32_t>(out, frames * 2);
    for (int i = 0; i < frames; ++i) put<std::int16_t>(out, 16384);
    return out;
}

// folder に作り物のプロジェクトを置いて、その .cwp を返す
inline std::filesystem::path project(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder / "Audio");
    write(folder / "demo.cwp", song());
    write(folder / "Audio" / "take 1.wav", wav(8000, 8000));
    return folder / "demo.cwp";
}

template <class FakeView, class FakeSaver, class FakeAudio, class Check>
void run(const std::filesystem::path& folder, Check check) {
    const auto imported = dropa::cakewalk::import(project(folder));
    check(imported.has_value(), "cakewalk project is read");
    if (!imported) return;
    const auto& tracks = imported->project.tracks();
    check(imported->project.bpm == 160.0 && tracks.size() == 4 && imported->project.name == "demo", "cakewalk tempo and tracks");
    if (tracks.size() != 4) return;
    const auto& piano = tracks[0].notes;
    check(piano.size() == 3 && piano[2].pitch == 67 && piano[2].start == 9.0 && piano[2].length == 1.0 && piano[0].start == 1.0 && piano[0].length == 1.0 && piano[0].velocity == 80 &&
              piano[1].start == 2.0 && piano[1].length == 3.0 && piano[1].velocity == 1,
          "cakewalk notes: trimmed, layered and offset");
    const auto& spare = tracks[1];
    check(spare.name == "piano_hidden" && spare.strip.mute && !tracks[0].strip.mute && spare.notes.size() == 3 && spare.notes[0].pitch == 64 &&
              spare.notes[0].start == 0.0 && spare.notes[1].pitch == 65 && spare.notes[2].start == 8.0,
          "cakewalk trimmed notes are kept on a muted track");
    const auto& drum = tracks[2];
    check(drum.drum && drum.notes.size() == 2 && drum.notes[0].pitch == 42 && drum.notes[1].pitch == 49, "cakewalk drums use the pads");
    const auto& vocal = tracks[3];
    check(vocal.audio && vocal.name == "vocal" && vocal.clips.size() == 1 && vocal.clips[0].start == 2.0 &&
              vocal.clips[0].sample->data.size() == 4000 && vocal.clips[0].sample->data[0] == 0.5f && imported->lostSound,
          "cakewalk audio is placed and trimmed, a missing file is reported");

    // 壊れたファイルは、落ちずに断る
    const Bytes whole = song();
    for (std::size_t cut = 0; cut < whole.size(); cut += 7) dropa::cakewalk::parse(whole.data(), cut);
    for (std::size_t at = 30; at < whole.size(); at += 5) {
        Bytes broken = whole;
        broken[at] = 0xff;
        dropa::cakewalk::parse(broken.data(), broken.size());
    }
    const Bytes other(200, 'x');
    check(!dropa::cakewalk::parse(other.data(), other.size()), "other files are refused");

    // 画面の命令で開くと、隣に .dropa ができる。元のファイルは残る
    dropa::ProjectStore store(folder / "work");
    FakeView view;
    FakeSaver saver;
    FakeAudio audio;
    dropa::MainViewModel model(store, view, saver, audio, {}, folder);
    model.handle(nlohmann::json{{"type", "ready"}}.dump());
    check(view.folder["cakewalk"].size() == 1, "cakewalk projects are listed");
    const std::string path = view.folder["cakewalk"][0]["path"];
    model.handle(nlohmann::json{{"type", "open"}, {"path", path}}.dump());
    check(view.state["tracks"].size() == 4 && std::filesystem::exists(folder / "demo.dropa") && view.error == "lostImport",
          "opening a cakewalk project makes a dropa project");
    model.handle(nlohmann::json{{"type", "open"}, {"path", path}}.dump());
    check(std::filesystem::exists(folder / "demo_1.dropa") && std::filesystem::exists(folder / "demo.cwp"), "nothing is overwritten");
    model.handle(nlohmann::json{{"type", "home"}}.dump());
    const auto reopened = store.open(folder / "demo.dropa");
    check(reopened && reopened->tracks().size() == 4 && reopened->tracks()[3].clips.size() == 1 && !store.lostSound(),
          "the imported audio is saved");
    store.close();
}

}  // namespace cakewalk_test
