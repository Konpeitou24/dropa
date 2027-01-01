#include "FileOps.h"

#include <algorithm>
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
    for (int number = 1; fs::exists(target, error); ++number) {
        target = folder / fromUtf8(toUtf8(file.stem()) + "_" + std::to_string(number) + ".dropa");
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

fs::path copyFolder(const fs::path& source, const fs::path& into) {
    std::error_code error;
    if (!fs::is_directory(source, error) || !fs::is_directory(into, error)) return {};
    const fs::path from = fs::weakly_canonical(source, error), to = fs::weakly_canonical(into, error);
    if (error || !from.has_filename() || std::mismatch(from.begin(), from.end(), to.begin(), to.end()).first == from.end()) return {};
    fs::path target = to / from.filename();
    for (int number = 1; fs::exists(target, error); ++number) {
        target = to / fromUtf8(toUtf8(from.filename()) + "_" + std::to_string(number));
    }
    // リンクの先は追わない(外の大きな場所や、輪になったフォルダーを写さない)
    fs::copy(from, target, fs::copy_options::recursive | fs::copy_options::skip_symlinks, error);
    if (!error) return target;
    fs::remove_all(target, error);  // ここで作った分だけ消す
    return {};
}

}  // namespace dropa
