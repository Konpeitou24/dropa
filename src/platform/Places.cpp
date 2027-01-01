#include "Places.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>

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

fs::path exportFolder() { return knownFolder(FOLDERID_Music) / L"Dropa"; }

std::vector<Place> standardPlaces() {
    std::vector<Place> places = {
        {"", "dropa", defaultProjectFolder()},
        {"", "desktop", knownFolder(FOLDERID_Desktop)},
        {"", "documents", knownFolder(FOLDERID_Documents)},
        {"", "music", knownFolder(FOLDERID_Music)},
    };
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(drives & (1u << i))) continue;
        const std::string letter(1, static_cast<char>('A' + i));
        places.push_back({letter + ":", "drive", fs::path(letter + ":\\")});
    }
    return places;
}

fs::path bundledEffectFolder() {
    wchar_t self[32768];
    return GetModuleFileNameW(nullptr, self, 32768) ? fs::path(self).parent_path() / L"effects" : fs::path();
}

std::vector<fs::path> standardPluginFolders() {
    std::vector<fs::path> folders{bundledEffectFolder()};
    for (const auto& base : {knownFolder(FOLDERID_ProgramFilesCommon), knownFolder(FOLDERID_UserProgramFilesCommon)}) {
        if (!base.empty()) folders.push_back(base / L"VST3");
    }
    return folders;
}

fs::path pickFolder(void* ownerWindow) {
    fs::path result;
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return result;
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(static_cast<HWND>(ownerWindow))) && SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR raw = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) result = raw;
        CoTaskMemFree(raw);
        item->Release();
    }
    dialog->Release();
    return result;
}

}  // namespace dropa::platform
