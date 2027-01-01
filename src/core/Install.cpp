#include "Install.h"

#include <system_error>
#include <vector>

#include "PathText.h"

namespace fs = std::filesystem;

namespace dropa::install {
namespace {

fs::path withSuffix(fs::path path, const char* suffix) {
    path += suffix;
    return path;
}

}  // namespace

bool swapIn(const fs::path& staged, const fs::path& folder, const std::string& exeName) {
    std::error_code error;
    std::vector<fs::path> targets;

    // まず全部を「.new」として導入先へ写す。ここで失敗しても、いまの版には触れていない
    // 同梱のエフェクトは、読み込み中だとフォルダごとは改名できないので、中のファイルを1つずつ入れ替える
    std::vector<std::pair<fs::path, fs::path>> sources;  // {写す元, 置き先}
    for (const auto& entry : fs::directory_iterator(staged, error)) {
        const fs::path name = entry.path().filename();
        if (name != "effects" || !entry.is_directory()) {
            sources.push_back({entry.path(), folder / (name == "Dropa.exe" ? fromUtf8(exeName) : name)});
            continue;
        }
        for (const auto& file : fs::recursive_directory_iterator(entry.path(), error)) {
            if (!file.is_directory()) sources.push_back({file.path(), folder / file.path().lexically_relative(staged)});
        }
    }
    for (const auto& [source, target] : sources) {
        if (error) break;
        fs::create_directories(target.parent_path(), error);
        const fs::path fresh = withSuffix(target, ".new");
        fs::remove_all(fresh, error);
        fs::copy(source, fresh, fs::copy_options::recursive, error);
        targets.push_back(target);
        if (error) break;
    }
    bool ok = !error && !targets.empty();

    std::size_t swapped = 0;
    for (; ok && swapped < targets.size(); ++swapped) {
        const fs::path& target = targets[swapped];
        const fs::path old = withSuffix(target, ".old");
        fs::remove_all(old, error);
        if (fs::exists(target)) {
            fs::rename(target, old, error);
            if (error) break;
        }
        fs::rename(withSuffix(target, ".new"), target, error);
        if (error) {
            std::error_code ignored;
            fs::rename(old, target, ignored);
            break;
        }
    }
    ok = ok && swapped == targets.size();

    if (!ok) {
        for (std::size_t i = 0; i < swapped; ++i) {
            const fs::path old = withSuffix(targets[i], ".old");
            if (!fs::exists(old)) continue;
            fs::remove_all(targets[i], error);
            fs::rename(old, targets[i], error);
        }
    }
    for (const fs::path& target : targets) fs::remove_all(withSuffix(target, ".new"), error);
    return ok;
}

void removeOld(const fs::path& folder, const std::string& exeName) {
    std::error_code error;
    for (const char* name : {"ui", "LICENSE.txt", "LICENSE-EXCEPTION.txt", "THIRD-PARTY-LICENSES.txt"}) {
        fs::remove_all(withSuffix(folder / name, ".old"), error);
    }
    fs::remove_all(withSuffix(folder / fromUtf8(exeName), ".old"), error);
    std::vector<fs::path> left;
    for (const auto& file : fs::recursive_directory_iterator(folder / "effects", error)) {
        if (file.path().extension() == ".old") left.push_back(file.path());
    }
    for (const fs::path& file : left) fs::remove(file, error);
}

}  // namespace dropa::install
