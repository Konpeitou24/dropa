#include <vector>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "../src/core/PathText.h"
#include "../src/core/ProjectArchive.h"
#include "../src/core/ProjectStore.h"
#include "../src/core/Metronome.h"
#include "../src/viewmodel/MainViewModel.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

struct FakeView : dropa::IViewChannel {
    json state, folder, error;
    void send(const std::string& text) override {
        const json message = json::parse(text);
        if (message["type"] == "state") state = message["project"];
        if (message["type"] == "folder") folder = message;
        if (message["type"] == "error") error = message["where"];
    }
};

struct FakeSaver : dropa::IAutoSaver {
    bool pending = false;
    void schedule() override { pending = true; }
    void cancel() override { pending = false; }
};

struct FakeAudio : dropa::IAudioEngine {
    bool playing = false;
    double bpm = 0;
    bool play() override { return playing = true; }
    void stop() override { playing = false; }
    bool isPlaying() const override { return playing; }
    void setBpm(double value) override { bpm = value; }
    void setClickEnabled(bool) override {}
    long long beat() const override { return 0; }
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

int main() {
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

    viewModel.handle(command({{"type", "togglePlay"}}));
    check(audio.playing && audio.bpm == 150.0, "play with project bpm");
    viewModel.handle(command({{"type", "togglePlay"}}));
    check(!audio.playing, "stop");
    viewModel.handle(command({{"type", "togglePlay"}}));
    viewModel.handle(command({{"type", "home"}}));
    check(!audio.playing, "closing project stops playback");
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(file)}}));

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

    std::ofstream(root / "broken.dropa") << "not a zip";
    viewModel.handle(command({{"type", "open"}, {"path", dropa::toUtf8(root / "broken.dropa")}}));
    check(view.error == "open" && view.state.is_null(), "broken file");
    viewModel.handle("not json");
    viewModel.handle("{\"type\":\"browse\"}");

    fs::remove_all(root);
    std::printf(failures == 0 ? "tests OK\n" : "tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
