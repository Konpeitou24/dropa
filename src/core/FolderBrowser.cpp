#include "FolderBrowser.h"

#include <algorithm>
#include <cctype>

#include "CakewalkImport.h"
#include "PathText.h"

namespace fs = std::filesystem;

namespace dropa {

FolderListing listFolder(const fs::path& folder) {
    FolderListing listing;
    std::error_code error;
    fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end;
    for (; !error && it != end; it.increment(error)) {
        const std::string name = toUtf8(it->path().filename());
        if (name.empty() || name[0] == '.' || name[0] == '$') continue;
        std::error_code ignored;
        if (it->is_directory(ignored)) {
            listing.folders.push_back(it->path());
        } else if (hasProjectExtension(it->path())) {
            listing.projects.push_back(it->path());
        } else if (cakewalk::isProjectFile(it->path())) {
            listing.cakewalk.push_back(it->path());
        }
    }
    std::sort(listing.folders.begin(), listing.folders.end());
    std::sort(listing.projects.begin(), listing.projects.end());
    std::sort(listing.cakewalk.begin(), listing.cakewalk.end());
    return listing;
}

std::vector<fs::path> findProjects(const fs::path& folder) {
    constexpr int kDepth = 6;
    constexpr int kVisited = 20000;  // 見る項目の上限
    std::vector<fs::path> found;
    std::error_code error;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end;
    for (int visited = 0; !error && it != end && visited < kVisited; it.increment(error), ++visited) {
        const std::string name = toUtf8(it->path().filename());
        std::error_code ignored;
        const bool directory = it->is_directory(ignored);
        if (name.empty() || name[0] == '.' || name[0] == '$') {
            if (directory) it.disable_recursion_pending();
            continue;
        }
        if (directory) {
            if (it.depth() >= kDepth) it.disable_recursion_pending();
        } else if (hasProjectExtension(it->path()) || cakewalk::isProjectFile(it->path())) {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

bool hasProjectExtension(const fs::path& file) {
    std::string extension = toUtf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".dropa";
}

bool isValidFileName(const std::string& name) {
    if (name.empty() || name.size() > 200 || name.back() == '.' || name.back() == ' ') return false;
    for (const char c : name) {
        if (static_cast<unsigned char>(c) < 0x20 || std::string("<>:\"/\\|?*").find(c) != std::string::npos) {
            return false;
        }
    }
    std::string stem = name.substr(0, name.find('.'));
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL") return false;
    const bool port = stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0);
    return !(port && stem[3] >= '1' && stem[3] <= '9');
}

}  // namespace dropa
