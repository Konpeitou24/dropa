#include "Places.h"

#include <windows.h>
#include <shlobj.h>

#include <string>

namespace fs = std::filesystem;

namespace dropa::platform {
namespace {

fs::path knownFolder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    fs::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) result = raw;
    CoTaskMemFree(raw);
    return result;
}

}  // namespace

fs::path appDataFolder() { return knownFolder(FOLDERID_LocalAppData) / L"Dropa"; }

fs::path defaultProjectFolder() {
    const fs::path documents = knownFolder(FOLDERID_Documents);
    const fs::path folder = documents / L"Dropa";
    std::error_code error;
    fs::create_directories(folder, error);
    return error ? documents : folder;
}

std::vector<Place> standardPlaces() {
    std::vector<Place> places = {
        {"Dropa", "dropa", defaultProjectFolder()},
        {"デスクトップ", "desktop", knownFolder(FOLDERID_Desktop)},
        {"ドキュメント", "documents", knownFolder(FOLDERID_Documents)},
        {"ミュージック", "music", knownFolder(FOLDERID_Music)},
    };
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(drives & (1u << i))) continue;
        const std::string letter(1, static_cast<char>('A' + i));
        places.push_back({letter + ":", "drive", fs::path(letter + ":\\")});
    }
    return places;
}

}  // namespace dropa::platform
