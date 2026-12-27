// ビルドの前に、この場所の Dropa を終了させる道具。taskkill は本体ではない窓に届くことがあるので、
// 本体の窓(DropaMainWindow)を選んで WM_CLOSE を送る(本体は保存してから閉じる)。強制終了はしない。
//   closeapp.exe <Dropa.exe のフルパス>   調べた結果は build.log に残る
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cwchar>

namespace {

BOOL CALLBACK closeMainWindow(HWND window, LPARAM target) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != static_cast<DWORD>(target)) return TRUE;
    wchar_t name[128] = {};
    GetClassNameW(window, name, 128);
    const bool main = wcscmp(name, L"DropaMainWindow") == 0;
    std::printf("  window %ls visible=%d%s\n", name, IsWindowVisible(window) ? 1 : 0, main ? " <- close" : "");
    if (main) PostMessageW(window, WM_CLOSE, 0, 0);
    return TRUE;
}

bool sameImage(HANDLE process, const wchar_t* path) {
    wchar_t image[1024] = {};
    DWORD size = 1024;
    return QueryFullProcessImageNameW(process, 0, image, &size) && _wcsicmp(image, path) == 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    wchar_t path[1024] = {};
    if (argc < 2 || !GetFullPathNameW(argv[1], 1024, path, nullptr)) return 1;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 1;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        const HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) continue;
        if (sameImage(process, path)) {
            std::printf("closeapp: running, pid %lu\n", entry.th32ProcessID);
            EnumWindows(closeMainWindow, static_cast<LPARAM>(entry.th32ProcessID));
            const bool ended = WaitForSingleObject(process, 10000) == WAIT_OBJECT_0;
            std::printf("closeapp: %s\n", ended ? "closed" : "still running after 10 seconds");
        }
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    return 0;
}
