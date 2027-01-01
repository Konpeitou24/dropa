#pragma once
// MIDI ファイルの書き出しと読み込み、コピーと貼り付け用の受け渡し
#include "../src/core/MidiFile.h"

template <class Check>
void testMidiFile(Check check) {
    using dropa::Note;
    const std::string data = dropa::midi::write(150.0, {{"lead", false, {{60, 0.0, 1.0, 0, 90}, {60, 1.0, 0.5}}}, {"empty", false, {}},
                                                        {"ドラム", true, {{36, 2.0, 0.25}}}});
    const auto parts = dropa::midi::parse(data);
    check(parts && parts->size() == 3, "midi tracks are kept");
    if (!parts || parts->size() != 3) return;
    check((*parts)[0].name == "lead" && (*parts)[0].notes.size() == 2 && (*parts)[0].notes[0].velocity == 90, "midi file round trip");
    check((*parts)[0].notes[1].start == 1.0 && (*parts)[0].notes[1].length == 0.5, "midi file round trip");
    check((*parts)[1].notes.empty() && (*parts)[2].drum && (*parts)[2].notes[0].start == 2.0, "midi file round trip");
    check(!dropa::midi::parse("MThd"), "midi file round trip");
    check(!dropa::midi::parse("not a midi file at all"), "midi file round trip");
    for (std::size_t size = 0; size < data.size(); ++size) dropa::midi::parse(data.substr(0, size));  // 途中で切れても落ちない
}

// 範囲をコピーして、コピーされた MIDI ファイルを貼り付け用に受け取る
template <class FakeView, class FakeSaver, class FakeAudio, class Check>
void testMidiCopy(const std::filesystem::path& folder, Check check) {
    std::filesystem::create_directories(folder);
    dropa::ProjectStore store(folder / "work");
    FakeView view;
    FakeSaver saver;
    FakeAudio audio;
    dropa::MainViewModel model(store, view, saver, audio, {}, folder);
    std::filesystem::path copied;
    model.clipboardPut = [&copied](const std::filesystem::path& file) { copied = file; return true; };
    model.clipboardMidi = [&copied] { return copied; };
    model.handle(R"({"type":"create","name":"midi copy","bpm":150})");
    if (view.state["tracks"].empty()) model.handle(R"({"type":"addTrack"})");
    const int id = view.state["tracks"][0]["id"];
    model.handle(nlohmann::json{{"type", "setRanges"}, {"ranges", {{{"track", id}, {"from", 4}, {"to", 8}, {"notes", {{60, 5.0, 1.0, 0, 90}}}}}}}.dump());
    model.handle(nlohmann::json{{"type", "copyMidi"}, {"tracks", {id}}, {"from", 4}, {"to", 8}}.dump());
    const auto parts = dropa::midi::load(copied);
    check(parts && parts->size() == 1 && parts->front().notes.size() == 1 && parts->front().notes[0].start == 1.0,
          "a range is copied as a MIDI file from its start");
    model.publishClipboardMidi();
    check(view.midi["span"] == 4.0 && view.midi["rows"][0][0][0] == 60 && view.midi["rows"][0][0][4] == 90,
          "a copied MIDI file is offered for pasting");
    model.handle(R"({"type":"home"})");
    store.close();
    std::error_code error;
    std::filesystem::remove(copied, error);
}
