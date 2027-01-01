// 自動アップデート: 公開版の情報の読み方と、ファイルの入れ替え
#pragma once
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

#include "../src/core/Install.h"
#include "../src/core/Release.h"

inline void testUpdate() {
    namespace fs = std::filesystem;
    const std::string hash(64, 'a');
    const auto json = [&](const std::string& url, const std::string& digest) {
        return R"({"tag_name":"v0.1.12","assets":[{"name":"Dropa-0.1.12-win64.zip","browser_download_url":")" + url +
               R"(","digest":")" + digest + R"("}]})";
    };
    const std::string url = "https://github.com/Konpeitou24/dropa/releases/download/v0.1.12/Dropa-0.1.12-win64.zip";
    const auto release = dropa::parseRelease(json(url, "sha256:" + hash));
    assert(release && release->version == "0.1.12" && release->sha256 == hash);
    assert(!dropa::parseRelease(json("https://example.com/Dropa-0.1.12-win64.zip", "sha256:" + hash)));
    assert(!dropa::parseRelease(json(url, "")));
    assert(!dropa::parseRelease("{") && !dropa::parseRelease(R"({"tag_name":"x","assets":[]})"));
    assert(dropa::isNewerVersion("0.1.12", "0.1.9") && !dropa::isNewerVersion("0.1.9", "0.1.9"));
    assert(dropa::isNewerVersion("0.2.1", "0.1.30") && !dropa::isNewerVersion("abc", "0.1.1"));

    // 版の種類: 安定版 > 同じ番号の印付き。印付きは通し番号の順(種類をまたいでも)
    assert(dropa::isNewerVersion("0.1.0", "0.1.0-develop.9") && !dropa::isNewerVersion("0.1.0-early.9", "0.1.0"));
    assert(dropa::isNewerVersion("0.1.0-develop.12", "0.1.0-early.11") && !dropa::isNewerVersion("0.1.0-rc.1", "0.0.1"));
    const auto item = [&](const std::string& version) {
        const std::string link = "https://github.com/Konpeitou24/dropa/releases/download/v" + version + "/Dropa-" + version + "-win64.zip";
        return R"({"tag_name":"v)" + version + R"(","assets":[{"name":"Dropa-)" + version + R"(-win64.zip","browser_download_url":")" + link +
               R"(","digest":"sha256:)" + hash + R"("}]})";
    };
    const std::string list = "[" + item("0.1.0-develop.3") + "," + item("0.1.0") + "," + item("0.2.0-early.4") + "," +
                             item("0.2.0-develop.5") + "]";
    using dropa::Channel;
    assert(dropa::pickRelease(list, Channel::Stable)->version == "0.1.0");
    assert(dropa::pickRelease(list, Channel::Early)->version == "0.2.0-early.4");
    assert(dropa::pickRelease(list, Channel::Dev)->version == "0.2.0-develop.5");
    assert(!dropa::pickRelease("[]", Channel::Dev) && !dropa::pickRelease("{}", Channel::Dev));
    assert(dropa::channelFrom("dev") == Channel::Dev && dropa::channelFrom("") == Channel::Stable);

    const fs::path root = fs::temp_directory_path() / "dropa_update_test";
    const auto write = [](const fs::path& file, const char* text) {
        fs::create_directories(file.parent_path());
        std::ofstream(file) << text;
    };
    const auto read = [](const fs::path& file) {
        std::string text;
        std::ifstream(file) >> text;
        return text;
    };
    fs::remove_all(root);
    write(root / "app" / "MyDropa.exe", "old");
    write(root / "app" / "ui" / "gone.js", "old");
    write(root / "new" / "Dropa.exe", "new");
    write(root / "new" / "ui" / "index.html", "new");
    fs::create_directories(root / "new" / "effects" / "A.vst3");
    write(root / "new" / "effects" / "A.vst3" / "dll", "new");
    fs::create_directories(root / "app" / "effects" / "A.vst3");
    write(root / "app" / "effects" / "A.vst3" / "dll", "old");
    // 名前を変えて使っている exe も、その名前のまま入れ替える
    assert(dropa::install::swapIn(root / "new", root / "app", "MyDropa.exe"));
    assert(read(root / "app" / "MyDropa.exe") == "new" && read(root / "app" / "ui" / "index.html") == "new");
    assert(!fs::exists(root / "app" / "ui" / "gone.js") && fs::exists(root / "app" / "MyDropa.exe.old"));
    assert(read(root / "app" / "effects" / "A.vst3" / "dll") == "new");
    write(root / "app" / "mine.old", "keep");
    dropa::install::removeOld(root / "app", "MyDropa.exe");
    assert(fs::exists(root / "app" / "mine.old"));
    assert(!fs::exists(root / "app" / "MyDropa.exe.old") && !fs::exists(root / "app" / "ui.old"));
    assert(!fs::exists(root / "app" / "effects" / "A.vst3" / "dll.old"));
    assert(!dropa::install::swapIn(root / "none", root / "app", "MyDropa.exe"));
    assert(read(root / "app" / "MyDropa.exe") == "new");
    fs::remove_all(root);
}
