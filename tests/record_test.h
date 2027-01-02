#pragma once
#include "import_test.h"
// 録音: 位置そろえ、重なりの削り方、途中からの再生、保存、命令
#include "../src/core/Player.h"
#include "../src/core/ProjectArchive.h"
#include "../src/core/ProjectStore.h"
#include "../src/core/Recorder.h"
#include "../src/core/SampleFormat.h"
#include "../src/core/TrackRenderer.h"
#include "../src/audio/IAudioEngine.h"

#include <array>
#include "effect_test.h"
#include "export_test.h"

// 録音できる偽の音声出力の元
struct FakeInput : dropa::IAudioEngine {
    bool micBroken = false, taping = false;
    int silenced = 0;
    void silence() override { ++silenced; }
    bool startRecording() override { return taping = !micBroken; }
    dropa::Take stopRecording() override {
        taping = false;
        return {2.0, 100, 1, std::vector<float>(100, 0.5f)};
    }
    bool recording() const override { return taping; }
    int counted = 0, asked = 0;
    void countIn(int beats) override {
        counted = beats;
        asked = beats ? beats : asked;
    }
};

// 命令から: 録音を始めて止めると、オーディオトラックに置かれる
template <class Model, class Audio, class View, class Check>
void testRecordCommands(Model& viewModel, Audio& audio, View& view, const Check& check) {
    viewModel.handle(R"({"type":"addAudioTrack"})");
    const int id = view.state["tracks"].back()["id"];
    const auto record = [&](int track) { viewModel.handle(nlohmann::json{{"type", "toggleRecord"}, {"id", track}}.dump()); };
    const std::size_t count = view.state["tracks"].size();
    viewModel.handle(R"({"type":"togglePlay"})");
    viewModel.handle(R"({"type":"panic"})");  // 止まって、音も全部消す
    check(!audio.playing && audio.silenced == 1, "panic stops and silences");
    audio.micBroken = true;
    record(id);
    check(view.error == "record" && !audio.playing, "no input, nothing changes");
    audio.micBroken = false;
    record(0);
    check(!audio.playing && view.state["tracks"].size() == count, "nothing picked, nothing recorded or added");
    record(id);
    check(audio.playing && audio.taping && view.state["tracks"].size() == count, "R records on the picked track");
    record(id);
    const auto clips = view.state["tracks"].back()["clips"];
    check(!audio.playing && !audio.taping && clips.size() == 1 && clips[0][0] == 2.0, "R again places the take");
    const auto range = [&](const char* op, double from, double to) {
        viewModel.handle(nlohmann::json{{"type", "editClips"}, {"op", op}, {"id", id}, {"from", from}, {"to", to}}.dump());
        return view.state["tracks"].back()["clips"].size();
    };
    range("copy", 0.0, 16.0);
    check(range("erase", 0.0, 16.0) == 0, "a focused range of a take can be deleted");
    check(range("paste", 16.0, 32.0) == 1 && view.state["tracks"].back()["clips"][0][0] == 18.0, "and pasted elsewhere, keeping its place in the bar");
    check(range("duplicate", 16.0, 32.0) == 2, "and duplicated after itself");
    range("erase", 0.0, 100.0);
    record(id);
    viewModel.handle(R"({"type":"undo"})");
    check(!audio.taping && view.state["tracks"].back()["clips"].empty(), "undo while recording stops and takes it back");
    viewModel.handle(R"({"type":"redo"})");
    check(view.state["tracks"].back()["clips"].size() == 1, "and redo brings the take back");
    range("erase", 0.0, 100.0);
    record(id);
    viewModel.handle(R"({"type":"togglePlay"})");
    check(view.state["tracks"].size() == count, "stopping with play keeps the take on the picked track");
    viewModel.handle(nlohmann::json{{"type", "removeTrack"}, {"id", id}}.dump());

    // 鍵盤の演奏: 打ち込みのトラックに録ると、ノートになる。押さえたままでも残る
    viewModel.handle(R"({"type":"addTrack"})");
    const int keys = view.state["tracks"].back()["id"];
    record(keys);
    check(audio.playing && !audio.taping, "no microphone for a MIDI take");
    viewModel.handle(R"({"type":"midiNote","pitch":64,"velocity":90,"on":true})");
    viewModel.handle(R"({"type":"midiNote","pitch":64,"velocity":0,"on":false})");
    viewModel.handle(R"({"type":"midiNote","pitch":67,"velocity":80,"on":true})");
    record(keys);
    check(view.state["tracks"].back()["notes"].size() == 2, "playing is recorded as notes");
    viewModel.handle(nlohmann::json{{"type", "removeTrack"}, {"id", keys}}.dump());

    // 止まっている所から録る時だけ数える
    viewModel.handle(R"({"type":"addAudioTrack"})");
    const int counted = view.state["tracks"].back()["id"];
    viewModel.handle(nlohmann::json{{"type", "toggleRecord"}, {"id", counted}, {"count", 4}}.dump());
    check(audio.asked == 4 && audio.counted == 0 && audio.playing, "recording from a stop counts in");
    viewModel.handle(R"({"type":"togglePlay"})");
    viewModel.handle(nlohmann::json{{"type", "removeTrack"}, {"id", counted}}.dump());
    testImportAudio(viewModel, view, check);
}

// 頭より前の無音は落とし、早く入った音は残す
template <class Check>
void testLead(const Check& check) {
    dropa::Take quiet{1.0, 100, 1, std::vector<float>(200, 0.0f)};
    dropa::trimLead(quiet, 2.0, 60);
    check(std::abs(quiet.start - 2.0) < 1e-6 && quiet.data.size() == 100, "a silent lead-in is dropped");
    dropa::Take early{1.0, 100, 1, std::vector<float>(200, 0.0f)};
    early.data[80] = 0.5f;
    dropa::trimLead(early, 2.0, 60);
    check(std::abs(early.start - 1.79) < 1e-6 && early.data[1] == 0.5f, "an early attack is kept");
}

// 数えの間は、クリックだけが鳴って曲は進まない
template <class Check>
void testCountIn(const Check& check) {
    dropa::Player player;
    player.setBpm(120);
    player.countIn(4);
    player.start(48000, 8.0);
    std::vector<float> out(48000 * 2);
    player.render(out.data(), 48000, 2);
    float loudest = 0.0f;
    for (float v : out) loudest = (std::max)(loudest, std::abs(v));
    check(loudest > 0.2f && player.metronome().position() == 8.0 && std::abs(player.countRemaining() - 2.0) < 0.01, "count-in clicks, the song waits");
    player.render(out.data(), 48000, 2);
    player.render(out.data(), 24000, 2);
    check(player.countRemaining() == 0.0 && std::abs(player.metronome().position() - 9.0) < 0.001, "then the song starts");
}

// 音程: 少し低めの声を測って、寄せて、ならす。元の音は残る
template <class Check>
void testPitch(const Check& check) {
    using namespace dropa;
    Sample voice{"v1", "", 48000, 1, {}};
    double phase = 0.0;
    for (int i = 0; i < 48000; ++i) {
        const double midi = 57.4 + 0.4 * std::sin(6.2831853 * 5.5 * i / 48000.0);
        phase += 6.2831853 * 440.0 * std::pow(2.0, (midi - 69.0) / 12.0) / 48000.0;
        voice.data.push_back(static_cast<float>(0.3 * std::sin(phase) + 0.2 * std::sin(2 * phase + 1)));
    }
    const PitchTrack before = analyzePitch(voice);
    check(before.notes.size() == 1 && std::abs(before.notes[0].center - 57.4f) < 0.15f, "pitch is measured, off-grid");
    check(targetPitch(57.4f, 0) == 57.0f && targetPitch(63.05f, 0) == 63.0f && targetPitch(61.05f, 0) == 61.0f &&
              targetPitch(61.45f, 0) == 62.0f, "targets follow the key, keeping blue and clearly sung notes");
    Clip clip{0.0, std::make_shared<const Sample>(voice), nullptr, {}};
    applyTunes(clip, {{0, 0.0f, 1.0f, 1.0f, 0}});
    const PitchTrack after = analyzePitch(*clip.sample);
    float low = 200.0f, high = 0.0f;
    for (int f = 10; f < 90; ++f) { low = (std::min)(low, after.pitch[f]); high = (std::max)(high, after.pitch[f]); }
    check(clip.source && clip.sample->data.size() == voice.data.size() && std::abs(after.notes.at(0).center - 57.0f) < 0.1f &&
              high - low < 0.15f, "corrected and flattened");
    applyTunes(clip, {});
    check(!clip.source && clip.sample->data == voice.data, "the original comes back");

    // 滑らかは、音の出入りの跳ねを取る。切り分けた録音には、直し方が残る
    Project project;
    const int id = project.addAudioTrack().id;
    project.bpm = 60;
    applyTunes(clip, {{0, 0.0f, 0.0f, 0.0f, 0, 1.0f}});
    check(clip.source && clip.sample->data != voice.data, "smoothing changes the sound");
    project.addClip(id, clip);
    check(project.eraseRange(id, 0.4, 0.5), "a hole in the middle");
    const Track& track = project.tracks().back();
    check(track.clips.size() == 2 && track.clips[0].tunes.size() == 1 && track.clips[1].tunes.size() == 1 &&
              track.clips[1].tunes[0].smooth == 1.0f && track.clips[0].sample->id != track.clips[1].sample->id, "both halves keep the correction");
}

template <class Check>
void testRecording(const Check& check) {
    testPitch(check);
    using namespace dropa;
    Recorder recorder;
    recorder.begin(100, 1, 3);
    const std::vector<float> block{1, 2, 3, 4, 5};
    std::vector<float> in(block.size());
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = block[i] / 10.0f;
    recorder.feed(in.data(), in.size(), false, 0.0);  // 曲が鳴る前は捨てる
    recorder.feed(in.data(), in.size(), true, 2.0);   // 鳴り始めの回の入力も捨てる
    recorder.feed(in.data(), in.size(), true, 3.0);
    const Progress progress = recorder.progress();
    check(progress.start == 2.0 && progress.peaks.empty(), "recording starts where the song was");
    const Take take = recorder.finish();
    check(take.data.size() == 2 && take.data[0] == 0.4f, "latency is dropped from the head");

    std::uint8_t raw[8]{};
    const float source[2]{0.5f, -0.5f};
    for (const SampleFormat f : {SampleFormat::Int16, SampleFormat::Int24, SampleFormat::Int24in32, SampleFormat::Int32Low20}) {
        float back[1]{};
        for (int i = 0; i < 2; ++i) {
            writeSamples(source + i, 1, raw, 1, 1, f);
            readSamples(raw, 1, f, back);
            if (f != SampleFormat::Int32Low20) check(std::abs(back[0] - source[i]) < 0.001f, "input format round trip");
        }
    }

    Project project;
    project.setBpm(60.0);  // 1拍 = 1秒
    const int id = project.addAudioTrack().id;
    const auto sound = [](const char* name, int seconds, float value) {
        return std::make_shared<const Sample>(Sample{name, "", 8000, 1, std::vector<float>(8000 * seconds, value)});
    };
    check(project.addClip(id, {0.0, sound("a", 10, 0.25f)}), "clip added");
    check(project.addClip(id, {4.0, sound("b", 2, 0.5f)}), "clip over clip");
    const auto& clips = project.tracks()[0].clips;
    check(clips.size() == 3 && clips[0].sample->data.size() == 32000 && clips[2].start == 6.0 &&
              clips[2].sample->data.size() == 32000, "the old take is cut around the new one");
    check(!project.setNotes(id, 0, 4, {{60, 0, 1}}), "audio tracks take no notes");
    {
        Project other;
        const int track = other.addInstrumentTrack().id;
        other.setNotes(track, 0, 4, {{60, 0, 1}});
        check(other.setAudioTrack(track) && schedule(other).empty(), "switched to recording, notes are silent");
        check(other.addClip(track, {0.0, sound("c", 1, 0.1f)}) && schedule(other).size() == 1, "and it takes recordings");
        check(other.setBass808(track, false) && !other.tracks()[0].audio && schedule(other).front().pitch == 60, "notes come back");
    }

    // 録音は曲と一緒に保存され、60秒より長くても読み直せる
    const auto folder = std::filesystem::temp_directory_path() / "dropa_record_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    check(project.addClip(id, {20.0, sound("long", 90, 0.1f)}), "long take");
    {
        ProjectStore store(folder / "work");
        check(store.create(folder / "take.dropa", project).has_value(), "save takes");
    }
    ProjectStore store(folder / "work");
    const auto opened = store.open(folder / "take.dropa");
    check(opened && opened->tracks()[0].audio && opened->tracks()[0].clips.size() == 4 &&
              opened->tracks()[0].clips[3].sample->data.size() == 720000, "takes come back");
    store.close();

    // 後ろに重ねるトラックは曲の中に残り、名前を変えても付いてくる
    {
        ProjectStore view(folder / "view");
        const auto first = view.open(folder / "take.dropa");
        check(first && !view.peek(), "no overlay is chosen yet");
        view.setPeek({id});
        check(view.save(*first), "overlay choice is saved");
        view.close();
        std::filesystem::copy_file(folder / "take.dropa", folder / "renamed.dropa");
        check(view.open(folder / "renamed.dropa") && view.peek() == std::vector<int>{id}, "the overlay follows the file");
        view.close();
    }

    // 曲を閉じたら、プレイヤーは音を手放す
    {
        const auto kept = sound("kept", 1, 0.5f);
        dropa::Player player;
        player.setNotes({PlayNote{0.0, 1.0, 60, 1, kept}});
        player.audition(PlayNote{0.0, 1.0, 60, 1, kept}, 0.1);
        player.start(8000);
        check(kept.use_count() > 1, "the player holds the sound while the song is open");
        player.unload();
        check(kept.use_count() == 1, "and lets it go when the song closes");
        float out[64]{};
        player.start(8000);
        player.render(out, 32, 2);
    }

    // 読めない音があっても、保存で曲から消さない
    const auto broken = folder / "unpacked";
    check(archive::unpack(folder / "take.dropa", broken), "unpack takes");
    int kept = 0;
    for (const auto& entry : std::filesystem::directory_iterator(broken / "samples")) {
        if (!kept++) std::filesystem::resize_file(entry.path(), 0);
    }
    check(archive::pack(broken, folder / "take.dropa"), "pack a broken take");
    const auto damaged = store.open(folder / "take.dropa");
    check(damaged && store.lostSound() && damaged->tracks()[0].clips.size() < 4 && store.save(*damaged), "open with a lost take");
    store.close();
    std::filesystem::remove_all(broken);
    check(archive::unpack(folder / "take.dropa", broken), "unpack again");
    int after = 0;
    for (const auto& entry : std::filesystem::directory_iterator(broken / "samples")) after += entry.is_regular_file();
    check(after == kept && store.open(folder / "take.dropa").has_value() && store.lostSound(), "the lost take stays in the file");
    store.close();
    std::filesystem::remove_all(folder);

    // 途中から鳴らしても、録音は続きが鳴る
    TrackRenderer renderer(id);
    std::vector<PlayNote> notes = schedule(project);
    renderer.start(8000);
    renderer.swapNotes(notes);
    renderer.seek(5.0);
    std::array<double, 4> at{5.0, 5.000125, 5.00025, 5.000375};
    std::array<float, 4> left{}, right{};
    renderer.render(at.data(), 4, left.data(), right.data());
    check(left[0] == 0.5f && right[3] == 0.5f, "playing from the middle of a take, at its own level");
}
