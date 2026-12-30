#include "FileOps.h"

#include <string>

#include "FolderBrowser.h"
#include "PathText.h"

namespace fs = std::filesystem;

namespace dropa {

bool isProjectFile(const fs::path& file) {
    std::error_code error;
    return hasProjectExtension(file) && fs::is_regular_file(file, error);
}

bool transferProject(const fs::path& file, const fs::path& folder, bool move) {
    std::error_code error;
    if (!isProjectFile(file) || !fs::is_directory(folder, error)) return false;
    fs::path target = folder / file.filename();
    if (move && fs::equivalent(file.parent_path(), folder, error)) return true;  // 同じ場所へ移すのは何もしない
    for (int number = 2; fs::exists(target, error); ++number) {
        target = folder / fromUtf8(toUtf8(file.stem()) + " (" + std::to_string(number) + ").dropa");
    }
    error.clear();
    if (move) {
        fs::rename(file, target, error);
        if (!error) return true;
        error.clear();  // 別のドライブへは、写してから元を消す
    }
    if (!fs::copy_file(file, target, error) || error) return false;
    if (move && !fs::remove(file, error)) return false;
    return true;
}

}  // namespace dropa
