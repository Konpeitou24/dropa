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
    for (const auto& entry : fs::directory_iterator(staged, error)) {
        const fs::path name = entry.path().filename();
        const fs::path target = folder / (name == "Dropa.exe" ? fromUtf8(exeName) : name);
        const fs::path fresh = withSuffix(target, ".new");
        fs::remove_all(fresh, error);
        fs::copy(entry.path(), fresh, fs::copy_options::recursive, error);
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
}

}  // namespace dropa::install
