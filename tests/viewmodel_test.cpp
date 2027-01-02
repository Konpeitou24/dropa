#include <vector>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include "../src/core/Drums.h"
#include "../src/core/PadShape.h"
#include "../src/core/PathText.h"
#include "../src/core/PluginCatalog.h"
#include "../src/core/ProjectArchive.h"
#include "../src/core/ProjectStore.h"
#include "../src/core/Metronome.h"
#include "../src/core/Player.h"
#include "alive_test.h"
#include "guitar_test.h"
#include "lookahead_test.h"
#include "update_test.h"
#include "../src/viewmodel/MainViewModel.h"
#include "fileops_test.h"
#include "padmix_test.h"
#include "loop_test.h"
#include "record_test.h"
#include "cakewalk_test.h"
#include "midi_test.h"
#include "automation_test.h"
namespace fs = std::filesystem;
using nlohmann::json;
namespace {
// 押さえている間だけ 0.5 を出す、差し込み口の確認用の音源
struct FakeInstrument : dropa::IInstrument {
    int held = 0, resets = 0;
    float value = 0.5f;
    void prepare(double, int) override {}
    void reset() override { held = 0; ++resets; }
    void process(const dropa::NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override {
        std::size_t next = 0;
        for (int i = 0; i < frames; ++i) {
            for (; next < count && events[next].offset == i; ++next) held += events[next].on ? 1 : -1;
            if (held > 0) left[i] = right[i] = value;
        }
    }
};
struct FakeView : dropa::IViewChannel {
    json state, folder, error, midi;
    void send(const std::string& text) override {
        const json message = json::parse(text);
        if (message["type"] == "state") state = message["project"];
        if (message["type"] == "folder") folder = message;
        if (message["type"] == "midiClipboard") midi = message;
        if (message["type"] == "error") error = message["where"];
    }
};
struct FakeSaver : dropa::IAutoSaver {
    bool pending = false;
    void schedule() override { pending = true; }
    void cancel() override { pending = false; }
};
struct FakeAudio : FakeInput {
    bool playing = false;
    double bpm = 0;
    bool broken = false;  // 外部の部品が例外を投げる状況
    double from = 0;
    bool play(double value) override {
        from = value;
        if (broken) throw std::runtime_error("device");
        return playing = true;
    }
    void stop() override { playing = false; }
    bool isPlaying() const override { return playing; }
    void setBpm(double value) override { bpm = value; }
    void setClickEnabled(bool) override {}
    long long beat() const override { return 0; }
    std::vector<dropa::PlayNote> notes;
    void setMix(dropa::Mix m) override { mix = std::move(m); }
    std::vector<dropa::PlayNote> auditions;
    void audition(const dropa::PlayNote& note, double, dropa::Mix) override { auditions.push_back(note); }
    dropa::Levels takeLevels() override { return {}; }
    dropa::Mix mix;
    void setNotes(std::vector<dropa::PlayNote> value) override { notes = std::move(value); }
};

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("NG: %s\n", what);
        ++failures;
    }
}
std::string command(const json& message) { return message.dump(); }

}  // namespace

// 808ベース: 鳴っている間は音が出て、離すと消える。選んだ音源は音の並びに伝わる
void test808() {
    dropa::Bass808 bass;
    bass.start(55.0, 48000);
    float peak = 0.0f;
    for (int i = 0; i < 24000; ++i) peak = std::max(peak, std::abs(bass.next(true)));
    assert(peak > 0.5f && peak <= 1.0f && !bass.done());
    for (int i = 0; i < 24000; ++i) bass.next(false);
    assert(bass.done());

    dropa::Project project;
    const int id = project.addInstrumentTrack().id;
    assert(project.setBass808(id, true) && !project.setBass808(id, true));
    assert(project.setNotes(id, 0.0, 4.0, {{36, 0.0, 1.0, 0}}));
    assert(dropa::schedule(project).front().bass808);
    assert(project.setKnob808(id, 3, 2.0) && project.tracks().front().knobs808[3] == 1.0 && !project.setKnob808(id, 9, 0.5));
    assert(dropa::schedule(project).front().knobs808[3] == 1.0);
    testGuitar();
    // つまみをどこへ回しても、音は壊れず割れない
    for (int bits = 0; bits < 32; ++bits) {
        dropa::Bass808Knobs knobs{};
        for (int k = 0; k < 5; ++k) knobs[k] = (bits >> k) & 1;
        dropa::Bass808 extreme;
        extreme.start(41.2, 48000, knobs);
        for (int i = 0; i < 24000; ++i) assert(std::abs(extreme.next(true)) < 1.0f);
    }
    assert(project.setDrum(id, true) && project.setBass808(id, false) && !project.tracks().front().drum);
}
int main() {
    test808();
    testUpdate();
    const fs::path root = fs::temp_directory_path() / "dropa_test";
    fs::remove_all(root);
    fs::create_directories(root / "songs");
    dropa::ProjectStore store(root / "work");
    FakeView view;
    FakeSaver saver;
    FakeAudio audio;
    dropa::MainViewModel viewModel(store, view, saver, audio, {}, root / "songs");

    viewModel.handle(command({{"type", "ready"}}));
    check(view.state.is_null(), "no project at start");

    testAlive(root / "alive", check), testFileOps(root / "files", check), testPadMix(check), testLoop(check), testRecording(check), testCountIn(check), testLead(check), testExport(check), cakewalk_test::run<FakeView, FakeSaver, FakeAudio>(root / "cakewalk", check), testMidiFile(check), testMidiCopy<FakeView, FakeSaver, FakeAudio>(root / "midi", check), testAutomation<FakeView, FakeSaver, FakeAudio>(root / "automation", check);
    viewModel.handle(command({{"type", "newFolder"}, {"name", "日本語 フォルダ"}}));
    const fs::path folder = root / "songs" / dropa::fromUtf8("日本語 フォルダ");
    check(fs::is_directory(folder), "new folder");

    viewModel.handle(command({{"type", "create"}, {"name", "テスト曲"}, {"bpm", 150}}));
    const fs::path file = folder / dropa::fromUtf8("テスト曲.dropa");
    check(fs::exists(file) && view.state["bpm"] == 150.0, "create project");

    {
        const auto info = store.inspect(file);
        check(info && info->bpm == 150.0 && info->createdAt > 0 && info->modifiedAt > 0 && info->size > 0, "inspect project");
        check(!store.inspect(root / "songs" / "none.dropa"), "inspect missing file");
        viewModel.handle(command({{"type", "inspect"}, {"path", dropa::toUtf8(file)}}));
    }
    testRecordCommands(viewModel, audio, view, check);
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(audio.playing && audio.bpm == 150.0, "play with project bpm");
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(!audio.playing, "stop");
    viewModel.handle(command({{"type", "togglePlay"}}));
    viewModel.handle(command({{"type", "home"}}));
    check(!audio.playing, "closing project stops playback");
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(file)}}));

    {  // 元に戻す / やり直し
        const auto send = [&](const char* type) { viewModel.handle(command({{"type", type}})); };
        viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(file)}}));
        const auto count = [&] { return store.inspect(file)->tracks; };
        viewModel.save();
        const int before = count();
        send("addTrack");
        send("undo");
        viewModel.save();
        check(count() == before, "undo add track");
        send("redo");
        viewModel.save();
        check(count() == before + 1, "redo add track");
        send("undo");
        send("undo");  // 開いた時より前には戻らない
        viewModel.save();
        check(count() == before, "undo stops at opened state");
    }
    {  // トラック名の変更
        dropa::Project project;
        project.addInstrumentTrack();
        check(project.renameTrack(1, "ベース") && !project.renameTrack(1, "ベース") && !project.renameTrack(9, "x"), "rename track");
    }

    {  // MIDI: ノート、保存して開き直す、仮音源で鳴る
        dropa::Project project;
        project.addInstrumentTrack();
        check(project.setNotes(1, 4, 8, {{69, 5.0, 1.0}, {200, 4.0, 1.0}, {60, 9.0, 1.0}}), "set notes in focus");
        check(project.setNotes(1, 0, 4, {{60, 0.0, 1.0}}), "set notes in another range");
        check(project.tracks()[0].notes.front().velocity == dropa::kDefaultVelocity, "default velocity");
        const auto notes = dropa::schedule(project);
        check(notes.size() == 2 && notes[0].start == 0.0 && notes[1].start == 5.0, "only the focused range changes");

        const auto midiFile = root / "songs" / "midi.dropa";
        dropa::ProjectStore other(root / "work2");
        project.name = "midi";
        check(other.create(midiFile, project).has_value(), "save notes");
        other.close();
        const auto loaded = other.open(midiFile);
        check(loaded && loaded->tracks()[0].notes.size() == 2, "reload notes");
        other.close();

        dropa::Player player;
        player.setNotes({{1.0, 2.0, 69}});
        player.metronome().setClickEnabled(false);
        player.start(48000);
        std::vector<float> out(72000);
        player.render(out.data(), 72000, 1);  // 120BPM: 0.5秒から1秒まで鳴る
        const auto loud = [&](int from, int to) {
            for (int i = from; i < to; ++i) if (std::abs(out[i]) > 0.02f) return true;
            return false;
        };
        check(!loud(0, 23990) && loud(24000, 26000) && loud(40000, 48000) && !loud(54000, 72000), "synth timing");
    }

    {  // True Peak: サンプルの間で超える波形を見つける
        dropa::TruePeak detector;
        float sample_peak = 0.0f, true_peak = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            // 周波数が1/4で位相が45度ずれた正弦波。サンプルは ±0.707 だが、間では 1.0 まで振れる
            const float value = static_cast<float>(std::sin(1.5707963267948966 * i + 0.7853981633974483));
            sample_peak = std::max(sample_peak, std::abs(value));
            const float found = detector.push(value);
            if (i > 24) true_peak = std::max(true_peak, found);
        }
        check(sample_peak < 0.72f && true_peak > 0.97f && true_peak < 1.03f, "true peak between samples");
    }

    {  // ミキサー: 音量・左右・ミュート・ソロ、マス、保存して開き直す
        dropa::Project project;
        project.addInstrumentTrack();
        project.addInstrumentTrack();
        project.setNotes(1, 0, 4, {{69, 0.0, 2.0}});
        check(project.setChannel(1, 9.0, -1.0, false, false) && project.tracks()[0].strip.volume == 2.0, "volume clamped");
        check(project.setChannel(1, 1.0, -1.0, false, false), "pan left");
        const auto render = [&](dropa::Levels* levels) {
            dropa::Player player;
            player.metronome().setClickEnabled(false);
            player.setNotes(dropa::schedule(project));
            player.setMix(dropa::mixdown(project));
            player.start(48000);
            std::vector<float> out(9600);
            player.render(out.data(), 4800, 2);
            if (levels) *levels = player.takeLevels();
            float left = 0, right = 0;
            for (int i = 0; i < 4800; ++i) {
                left = std::max(left, std::abs(out[i * 2]));
                right = std::max(right, std::abs(out[i * 2 + 1]));
            }
            return std::pair<float, float>{left, right};
        };
        dropa::Levels levels;
        auto peak = render(&levels);
        check(peak.first > 0.05f && peak.second == 0.0f, "panned left");
        check(levels.channels.size() == 2 && levels.channels[0][0] > 0.05f && levels.channels[0][1] == 0.0f && levels.channels[1][0] == 0.0f && levels.right == 0.0f, "meters");
        // 4800フレーム(120BPMで0.2拍)なら、区切り 0〜5 が順に届く
        check(levels.wave.size() == 6 && levels.wave.front().first == 0 && levels.wave.back().first == 5 && levels.wave[2].second > 0.05f, "wave");
        project.setChannel(2, 1.0, 0.0, false, true);
        check(render(nullptr).first == 0.0f, "solo silences others");
        project.setChannel(2, 1.0, 0.0, false, false);
        project.setChannel(1, 1.0, 0.0, true, false);
        check(render(nullptr).first == 0.0f, "mute");
        project.setChannel(1, 0.5, 0.25, false, false);
        project.setMaster(0.8);
        check(project.placeStrip(2, 3, 1) && !project.placeStrip(2, -1, 0), "place strip");

        const auto mixFile = root / "songs" / "mix.dropa";
        dropa::ProjectStore other(root / "work3");
        project.name = "mix";
        check(other.create(mixFile, project).has_value(), "save mix");
        other.close();
        const auto loaded = other.open(mixFile);
        check(loaded && loaded->master == 0.8 && loaded->tracks()[0].strip.volume == 0.5 &&
                  loaded->tracks()[0].strip.pan == 0.25 && loaded->tracks()[1].strip.column == 3 &&
                  loaded->tracks()[1].strip.row == 1, "reload mix");
        other.close();
    }

    {  // メトロノーム: 120BPM を2秒で4拍。拍の頭だけ音が出る
        dropa::Metronome metronome;
        metronome.start(48000);
        std::vector<float> samples(96000);
        metronome.render(samples.data(), 96000, 1);
        check(metronome.beat() == 3, "4 beats in 2 seconds");
        int clicks = 0, quiet = 48000;
        for (float x : samples) {
            if (std::abs(x) > 0.05f) {
                if (quiet > 4800) ++clicks;
                quiet = 0;
            } else {
                ++quiet;
            }
        }
        check(clicks == 4, "4 clicks");
    }

    viewModel.handle(command({{"type", "addTrack"}}));
    viewModel.handle(command({{"type", "addTrack"}}));
    viewModel.handle(command({{"type", "removeTrack"}, {"id", 1}}));
    viewModel.handle(command({{"type", "addTrack"}})), viewModel.handle(command({{"type", "addTrack"}}));
    viewModel.handle(command({{"type", "moveTracks"}, {"ids", {3, 4}}, {"to", 0}}));
    check(view.state["tracks"][0]["id"] == 3 && view.state["tracks"][1]["id"] == 4 && view.state["tracks"][2]["id"] == 2, "move tracks together");
    viewModel.handle(command({{"type", "removeTracks"}, {"ids", {3, 4}}}));
    check(view.state["tracks"].size() == 1 && view.state["tracks"][0]["id"] == 2, "remove tracks together");  testEffectCommands(viewModel, view, command, check);
    check(saver.pending && view.state["dirty"] == true, "change schedules save");
    check(viewModel.save() && !saver.pending && view.state["dirty"] == false, "auto save");

    viewModel.handle(command({{"type", "home"}}));
    check(view.state.is_null() && view.folder["projects"].size() == 1, "home lists the project");
    check(fs::is_empty(root / "work"), "work folder is cleaned");

    viewModel.handle(command({{"type", "create"}, {"name", "テスト曲"}}));
    check(view.error == "create", "no overwrite");
    viewModel.handle(command({{"type", "create"}, {"name", "a/b"}}));
    viewModel.handle(command({{"type", "create"}, {"name", "CON"}}));
    check(view.state.is_null(), "bad names");

    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(file)}}));
    check(view.state["name"] == "テスト曲" && view.state["tracks"].size() == 1 &&
              view.state["tracks"][0]["id"] == 2, "reopen");
    viewModel.handle(command({{"type", "addTrack"}}));
    check(view.state["tracks"][1]["id"] == 3, "ids continue");
    check(viewModel.closeProject(), "close saves");

    // 未知のファイル・項目が保存し直しても残ること
    const fs::path edit = root / "edit";
    check(dropa::archive::unpack(file, edit), "unpack");
    fs::create_directories(edit / "samples");
    std::ofstream(edit / "samples" / "kick.wav", std::ios::binary) << "RIFF";
    json manifest = json::parse(std::ifstream(edit / "project.json"));
    manifest["future"] = 1;
    std::ofstream(edit / "project.json") << manifest.dump();
    check(dropa::archive::pack(edit, file), "repack");
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(file)}}));
    viewModel.handle(command({{"type", "setBpm"}, {"bpm", 5000}}));
    check(view.state["bpm"] == 999.0, "bpm is clamped");
    viewModel.closeProject();
    fs::remove_all(edit);
    check(dropa::archive::unpack(file, edit) && fs::exists(edit / "samples" / "kick.wav") &&
              json::parse(std::ifstream(edit / "project.json"))["future"] == 1, "unknown data is kept");

    viewModel.handle(command({{"type", "create"}, {"name", "err"}, {"bpm", 120}}));
    audio.broken = true;
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(view.error == "unexpected" && !viewModel.isPlaying() && !view.state.is_null(), "survives a failing device");
    audio.broken = false;
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(viewModel.isPlaying(), "plays again after failure");
    viewModel.closeProject();

    viewModel.handle(command({{"type", "create"}, {"name", "marks"}, {"bpm", 120}}));
    viewModel.handle(command({{"type", "addTrack"}}));
    const int marked = view.state["tracks"][0]["id"];
    const std::size_t before = view.state["tracks"][0]["notes"].size();
    const json range = {{"track", marked}, {"from", 8}, {"to", 12}, {"notes", json::array({json::array({60, 8.0, 1.0})})}};
    viewModel.handle(command({{"type", "setRanges"}, {"ranges", json::array({range})}}));
    check(view.state["tracks"][0]["notes"].size() == before + 1, "set several ranges at once");
    viewModel.handle(command({{"type", "undo"}}));
    check(view.state["tracks"][0]["notes"].size() == before, "several ranges are undone together");
    viewModel.handle(command({{"type", "setNotes"}, {"track", marked}, {"from", 0}, {"to", 4},
                              {"notes", json::array({json::array({24, 0.0, 1.0, 1}), json::array({60, 0.0, 1.0, 9})})}}));
    viewModel.closeProject();
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(folder / "marks.dropa")}}));
    const json saved = view.state["tracks"][0]["notes"];
    check(saved[0][3] == 1 && saved[1][3] == 2, "chord marks are saved and clamped");
    viewModel.closeProject();

    struct FakeLog : dropa::IErrorLog {
        std::string text;
        void write(const std::string& where, const std::string& detail) override { text += where + ":" + detail + "\n"; }
    } log;
    dropa::MainViewModel logged(store, view, saver, audio, {}, root / "songs", log);
    logged.handle(command({{"type", "logError"}, {"detail", "boom"}}));
    logged.handle(command({{"type", "setMetronome"}}));
    check(log.text.find("ui:boom") != std::string::npos, "screen errors are logged");
    check(log.text.find("command setMetronome:") != std::string::npos, "broken commands are logged");

    viewModel.handle(command({{"type", "create"}, {"name", "seek"}, {"bpm", 120}}));
    viewModel.handle(command({{"type", "seek"}, {"beat", 8}}));
    check(!audio.playing && view.state.is_object(), "seek while stopped does not play");
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(audio.playing && audio.from == 8.0, "play from the chosen position");
    viewModel.handle(command({{"type", "seek"}, {"beat", 4}}));
    check(audio.playing && audio.from == 4.0, "seek while playing restarts there");
    viewModel.closeProject();
    {
        dropa::Player player;
        player.setNotes({dropa::PlayNote{}, dropa::PlayNote{}});
        player.start(48000, 4.0);
        std::vector<float> out(960);
        player.render(out.data(), 480, 2);
        check(player.metronome().beat() == 4, "metronome starts at the chosen beat");
    }

    std::ofstream(root / "broken.dropa") << "not a zip";
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(root / "broken.dropa")}}));
    check(view.error == "open" && view.state.is_null(), "broken file");
    viewModel.handle("not json");
    viewModel.handle("{\"type\":\"browse\"}");

    {
        // ドラムサンプラー: 閉じたハイハットは開いた音を止め、読み込んだ音は曲の中に残る
        const auto ring = [](int second) {
            dropa::Project drum;
            const int id = drum.addInstrumentTrack().id;
            drum.setDrum(id, true);
            std::vector<dropa::Note> notes{{46, 0.0, 0.25}};
            if (second) notes.push_back({second, 0.5, 0.25});
            drum.setNotes(id, 0, 4, notes);
            dropa::Player player;
            player.metronome().setBpm(240);
            player.metronome().setClickEnabled(false);
            player.setMix(dropa::mixdown(drum));
            player.setNotes(dropa::schedule(drum));
            player.start(48000);
            std::vector<float> out(48000);
            player.render(out.data(), 48000, 1);
            float sum = 0;
            for (int i = 12000; i < 24000; ++i) sum += std::abs(out[i]);
            return sum;
        };
        check(ring(42) < ring(0) * 0.6f || ring(42) < ring(36), "closed hat stops the open hat");
        check(ring(0) > 0.0f, "built-in drum sounds");
        {
            dropa::Project kit;
            const int id = kit.addInstrumentTrack().id;
            kit.setDrum(id, true);
            check(kit.setRows(id, {54, 36, 54, 3}) && kit.tracks()[0].rows == std::vector<int>({36, 54}), "drum rows drop unknown and repeated pitches");
        }
        {
            dropa::Project order;
            for (int i = 0; i < 3; ++i) order.addInstrumentTrack();
            const auto ids = [&order] { std::vector<int> out; for (const auto& t : order.tracks()) out.push_back(t.id); return out; };
            check(order.moveTrack(1, 2) && ids() == std::vector<int>({2, 3, 1}), "a track moves down");
            check(order.moveTrack(1, -5) && ids() == std::vector<int>({1, 2, 3}), "a track moves to the top, clamped");
            check(!order.moveTrack(2, 1) && !order.moveTrack(9, 0), "moving nothing changes nothing");
        }
        {
            dropa::Project kit;
            const int id = kit.addInstrumentTrack().id;
            kit.setDrum(id, true), kit.setRows(id, {36, 84});
            check(kit.renamePad(id, 84, "hit") && kit.tracks()[0].padNames.at(84) == "hit", "a drum row can be named");
            kit.setNotes(id, 0, 4, {{84, 1, 0.25}});
            check(kit.removePad(id, 84, {36}) && kit.tracks()[0].notes.empty() && kit.tracks()[0].padNames.empty() && kit.tracks()[0].rows == std::vector<int>({36}), "removing a row forgets its name and notes");
        }
        {
            dropa::Project kit;
            const int id = kit.addInstrumentTrack().id;
            kit.setDrum(id, true);
            const auto plain = dropa::drums::padSound(kit.tracks()[0], 36);
            check(!kit.setPadKnobs(id, 36, dropa::kFlatKnobs) && kit.setPadKnobs(id, 36, {0.25, 1.0, 0.0, 1.0, 1.0, 0.0}), "pad knobs are kept only when turned");
            const auto turned = dropa::drums::padSound(kit.tracks()[0], 36);
            check(turned->data.size() < plain->data.size() && turned->data.size() * 2 + 2 >= plain->data.size(), "an octave up is half as long");
            check(dropa::drums::padSound(kit.tracks()[0], 36) == turned, "the shaped sound is made once");
            kit.setPadKnobs(id, 36, {0.5, 0.5, 0.0, 1.0, 0.2, 0.0});
            check(dropa::drums::padSound(kit.tracks()[0], 36)->data.size() < plain->data.size() / 4, "release cuts the tail");
            kit.setPadKnobs(id, 36, {0.5, 0.5, 0.0, 1.0, 1.0, 0.8});
            const auto sent = dropa::drums::padSound(kit.tracks()[0], 36);
            check(sent->data.size() > plain->data.size(), "send adds the resonator tail");
            check(kit.setResonator(id, {0.9, 0.5, 0.5}) && !kit.setResonator(id, {0.9, 0.5, 0.5}) && dropa::drums::padSound(kit.tracks()[0], 36)->data.size() > sent->data.size(), "resonator decay lengthens the tail");
            check(dropa::drums::peaks(*plain, 8).size() == 16, "waveform columns");
            kit.setPadKnobs(id, 36, {0.5, 0.5, 0.0, 1.0, 1.0, 0.0, 0.7, 0.4});
            check(dropa::drums::padSound(kit.tracks()[0], 36)->data != plain->data, "mod bends the pitch");
            kit.setNotes(id, 0, 1, {{36, 0.25, 0.25}});
            check(kit.setSwing(id, 1.0) && dropa::schedule(kit)[0].start == 0.375, "swing delays the off beat");
            check(kit.setPadKnobs(id, 36, dropa::kFlatKnobs) && kit.tracks()[0].padKnobs.empty(), "back to flat forgets the knobs");
        }
        for (const int pitch : {52, 54, 55, 81, 82}) {
            const auto sound = dropa::drums::builtin(pitch);
            check(sound && dropa::drums::seconds(*sound) > 0.05, "percussion has a built-in sound");
        }
        check(dropa::drums::seconds(dropa::Sample{"a", "", 10, 1, {1.0f, 0.5f, 0.0f, 0.0f}}) == 0.2, "silent tail is not counted");

        viewModel.handle(command({{"type", "create"}, {"name", "kit"}, {"bpm", 120}}));
        viewModel.handle(command({{"type", "addTrack"}}));
        const int id = view.state["tracks"][0]["id"].get<int>();
        viewModel.handle(command({{"type", "setDrum"}, {"id", id}, {"drum", true}}));
        // 1.0f, 0.5f の2サンプル
        viewModel.handle(command({{"type", "setSample"}, {"id", id}, {"pitch", 36}, {"name", "kick.wav"}, {"rate", 48000}, {"channels", 1}, {"pcm", "AACAPwAAAD8="}}));
        check(view.state["tracks"][0]["pads"]["36"][1] == "kick.wav", "load a sample");
        const json hits = json::array({json::array({36, 0.0, 0.25}), json::array({38, 1.0, 0.25}), json::array({42, 1.5, 0.25}), json::array({46, 2.0, 0.25})});
        viewModel.handle(command({{"type", "setNotes"}, {"track", id}, {"from", 0}, {"to", 4}, {"notes", hits}}));
        viewModel.closeProject();
        viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(folder / "kit.dropa")}}));
        check(view.state["tracks"][0]["drum"] == true && view.state["tracks"][0]["pads"].contains("36"), "samples are saved in the project");
        check(view.state["tracks"][0]["ring"]["49"].get<double>() > 1.0, "cymbal ring length is published");
        const json groups = json::array({{{"name", "K"}, {"pitches", {36}}}, {{"name", "S"}, {"pitches", {38, 37}}}, {{"name", "H"}, {"pitches", {42, 44, 46}}}, {{"name", "T"}, {"pitches", {45}}}});
        viewModel.handle(command({{"type", "splitDrums"}, {"id", id}, {"groups", groups}}));
        check(view.state["tracks"].size() == 3 && view.state["tracks"][0]["pads"].contains("36") && view.state["tracks"][2]["notes"].size() == 2, "parallel out");
        viewModel.handle(command({{"type", "undo"}}));
        check(view.state["tracks"].size() == 1, "parallel out is undone at once");
        viewModel.closeProject();
    }

    fs::remove_all(root);
    {
        auto fake = std::make_shared<FakeInstrument>();
        const auto play = [&](float gain) {
            dropa::Player player;
            player.metronome().setClickEnabled(false);
            player.metronome().setBpm(120);  // 1拍 = 24000サンプル
            player.setInstruments({{1, fake}});
            player.setMix({{{1, gain, gain}}, 1.0f});
            player.setNotes({{0.5, 1.0, 60, 1}});
            player.start(48000.0);
            std::vector<float> out(48000);
            player.render(out.data(), 48000, 1);
            return out;
        };
        const auto out = play(1.0f);
        check(out[11999] == 0.0f && out[12000] == 0.5f && out[23999] == 0.5f && out[24000] == 0.0f,
              "an instrument gets note on and off at the exact sample");
        check(play(0.0f)[13000] == 0.0f, "the track volume applies to an instrument");
        fake->value = std::nanf("");
        check(play(1.0f)[13000] == 0.0f && fake->resets == 3, "broken instrument output is silenced");
    }

    {
        const fs::path root = fs::temp_directory_path() / "dropa-plugin-test";
        fs::remove_all(root);
        fs::create_directories(root / "Maker" / "Synth.VST3" / "Contents");
        std::ofstream(root / "Maker" / "Synth.VST3" / "Contents" / "inner.vst3") << "x";
        std::ofstream(root / "amp.vst3") << "x";
        std::ofstream(root / "readme.txt") << "x";
        const auto scan = dropa::scanPlugins({root, root / "nothing", root});
        check(scan.plugins.size() == 2 && scan.plugins[0].path.stem() == "amp" && scan.plugins[1].path.stem() == "Synth",
              "VST3 files and bundles are listed once, by name");
        check(scan.missing.size() == 1, "a folder that cannot be opened is reported");
        fs::remove_all(root);
    }

    {
        dropa::Project loud;
        loud.addInstrumentTrack();
        loud.setNotes(loud.tracks()[0].id, 0.0, 4.0, {{60, 0.0, 1.0, 0, 127}, {62, 1.0, 1.0}});
        const auto played = dropa::schedule(loud);
        check(played[0].velocity == 1.0f && played[1].velocity == dropa::kNormalVelocity, "note velocity is played");

        dropa::Project project;
        const int id = project.addInstrumentTrack().id;
        project.setNotes(id, 0.0, 16.0, {{60, 0.0, 1.0, 0}, {60, 8.0, 1.0, 0}});
        check(project.setTransposes({{9.0, 2}, {4.0, 0}}) && project.transposes().size() == 1 && project.transposes()[0].beat == 8.0,
              "transpose changes snap to bars and drop repeats");
        check(!project.setTransposes({{8.0, 2}}), "the same transpose list is not a change");
        const auto notes = dropa::schedule(project);
        check(notes[0].pitch == 60 && notes[1].pitch == 62 && project.tracks()[0].notes[1].pitch == 60,
              "playback is transposed, the written notes are not");
        project.setTransposes({{0.0, 99}});
        check(project.transposeAt(100.0) == dropa::kMaxTranspose, "transpose is limited");
    }

    {
        // 試し聞き: 曲を再生せず、決めた秒数だけ鳴って消える
        dropa::Player player;
        player.metronome().setClickEnabled(false);
        player.start(48000.0);
        player.setMix({{}, 1.0f});
        player.audition({0.0, 0.0, 60, 0}, 0.25);
        std::vector<float> out(48000);
        player.render(out.data(), 48000, 1);
        const auto loud = [&](int from, int to) {
            for (int i = from; i < to; ++i) {
                if (std::abs(out[i]) > 0.01f) return true;
            }
            return false;
        };
        check(loud(0, 6000) && !loud(24000, 48000), "an auditioned note sounds at once and ends by itself");
    }
    {
        // 強さとペダル: 差し込み音源へ届き、途中からの再生でもペダルは踏んだままになる
        struct Recorder : dropa::IInstrument {
            std::vector<dropa::NoteEvent> got;
            void prepare(double, int) override { got.reserve(16); }
            void reset() override { got.clear(); }
            void process(const dropa::NoteEvent* e, std::size_t n, float*, float*, int) noexcept override {
                got.insert(got.end(), e, e + n);
            }
        };
        const auto recorder = std::make_shared<Recorder>();
        dropa::PlayNote pedal{0.0, 4.0, 0, 1}, soft{2.0, 2.5, 60, 1};
        pedal.pedal = true;
        soft.velocity = 0.25f;
        dropa::Player player;
        player.metronome().setBpm(120);
        player.setInstruments({{1, recorder}});
        player.setNotes({pedal, soft});
        player.start(48000.0, 1.0);
        std::vector<float> out(96000);
        player.render(out.data(), 96000, 1);
        const auto& got = recorder->got;
        check(got.size() == 4 && got[0].pedal && got[0].on && got[1].velocity == 0.25f && got[3].pedal && !got[3].on,
              "velocity and pedal reach the instrument");
    }
    lookahead_test::run([](bool ok, const char* what) { check(ok, what); });
    lookahead_test::rateChange([](bool ok, const char* what) { check(ok, what); });
    std::printf(failures == 0 ? "tests OK\n" : "tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
