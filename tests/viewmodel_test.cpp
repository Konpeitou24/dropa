#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "../src/core/PathText.h"
#include "../src/core/ProjectArchive.h"
#include "../src/core/ProjectStore.h"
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
    dropa::MainViewModel viewModel(store, view, saver, {}, root / "songs");

    viewModel.handle(command({{"type", "ready"}}));
    check(view.state.is_null(), "no project at start");

    viewModel.handle(command({{"type", "newFolder"}, {"name", "日本語 フォルダ"}}));
    const fs::path folder = root / "songs" / dropa::fromUtf8("日本語 フォルダ");
    check(fs::is_directory(folder), "new folder");

    viewModel.handle(command({{"type", "create"}, {"name", "テスト曲"}, {"bpm", 150}}));
    const fs::path file = folder / dropa::fromUtf8("テスト曲.dropa");
    check(fs::exists(file) && view.state["bpm"] == 150.0, "create project");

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
