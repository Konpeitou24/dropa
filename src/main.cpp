#include <windows.h>

#include "core/ProjectStore.h"
#include "platform/LangJa.h"
#include "codec/OggWriter.h"
#include "platform/AutoSaveTimer.h"
#include "platform/CrashLog.h"
#include "platform/FileLog.h"
#include "platform/Places.h"
#include "platform/Responsive.h"
#include "platform/PluginHost.h"
#include "platform/ReaderProcess.h"
#include "platform/Trash.h"
#include "platform/AudioEngine.h"
#include "platform/Packaged.h"
#include "platform/Updater.h"
#include "version.h"  // build.bat が obj に作る
#include "platform/PluginEditor.h"
#include "view/PanelWindow.h"
#include "view/WebViewHost.h"
#include "view/WindowFrame.h"
#include "viewmodel/MainViewModel.h"
#include "platform/MidiClipboard.h"

namespace {

constexpr UINT_PTR kTransportTimer = 2;  // 再生中の位置表示の更新
constexpr UINT kPickFolder = WM_APP + 1;  // 画面からの通知を抜けてから、フォルダ選択の窓を開く

// ウィンドウの出来事を届ける相手
struct AppContext {
    dropa::WebViewHost* view;
    dropa::MainViewModel* viewModel;
    dropa::PanelWindow* panel;
    bool ticking = false;  // 位置を送るタイマーが動いている
};

// 動いている時は掛け直さない(掛け直すと数え直しになり、指示が続く間は画面が更新されなくなる)
void startTicking(HWND window, AppContext& app) {
    if (!app.ticking) app.ticking = SetTimer(window, kTransportTimer, 30, nullptr) != 0;
}

// 最大化ボタンの見た目を合わせるために状態を画面へ送る
void sendWindowState(HWND window, dropa::IViewChannel& view) {
    view.send(IsZoomed(window) ? "{\"type\":\"window\",\"maximized\":true}"
                               : "{\"type\":\"window\",\"maximized\":false}");
}

// 保存できないまま閉じようとしたときだけ確認する
bool canClose(HWND window, dropa::MainViewModel& viewModel) {
    viewModel.finishRecording();
    if (viewModel.save()) return true;
    return MessageBoxW(window, dropa::lang::kConfirmDiscard, dropa::lang::kAppName,
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<AppContext*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCALCSIZE:
        return dropa::frame::calcClientArea(window, wParam, lParam);
    case WM_SIZE:
        if (app) {
            app->view->setVisible(wParam != SIZE_MINIMIZED);
            app->view->resize();
            sendWindowState(window, *app->view);
            app->panel->follow();
        }
        return 0;
    case WM_SETFOCUS:  // 窓が前に戻った時、キー(Space の再生・停止など)を画面へ届ける
        if (app) app->view->focus();
        return 0;
    case WM_CLIPBOARDUPDATE:  // 自分で書いた分は、読み直さない
        if (app && GetClipboardOwner() != window) app->viewModel->publishClipboardMidi();
        return 0;
    case WM_MOVE:
        if (app) app->panel->follow();
        return 0;
    case WM_ACTIVATE:  // パネルを触っても、本体のタイトルバーを非アクティブの見た目にしない
        if (app && LOWORD(wParam) == WA_INACTIVE && app->panel->handle() &&
            reinterpret_cast<HWND>(lParam) == app->panel->handle()) {
            PostMessageW(window, WM_NCACTIVATE, TRUE, 0);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    case WM_TIMER:
        if (app && wParam == dropa::platform::AutoSaveTimer::kId) {
            app->viewModel->save();
            if (app->viewModel->busy()) startTicking(window, *app);  // 作り直しの波形を送る
        }
        if (app && wParam == kTransportTimer) {
            app->viewModel->tick();
            if (!app->viewModel->busy()) {
                KillTimer(window, kTransportTimer);
                app->ticking = false;
            }
        }
        return 0;
    case kPickFolder:
        if (app) {
            const auto folder = dropa::platform::pickFolder(window);
            if (!folder.empty()) app->viewModel->publishPickedFolder(folder);
        }
        return 0;
    case WM_CLOSE:
        if (app && !canClose(window, *app->viewModel)) return 0;
        DestroyWindow(window);
        return 0;
    case WM_ENDSESSION:  // Windows の終了・サインアウト
        if (app && wParam) {
            app->viewModel->finishRecording();
            app->viewModel->save();
        }
        return 0;
    case WM_DESTROY:
        if (app) {
            app->viewModel->discardProject();
            app->panel->close();
            app->view->close();
        }
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

}  // namespace

// ここで部品を組み立てて注入する(DI)。
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int showCommand) {
    if (dropa::platform::runPluginScanProcess()) return 0;  // VST3 の調査だけして終わる
    if (dropa::platform::runReadAheadProcess()) return 0;   // 先読み用の子プロセスとして起動された
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    dropa::platform::finishUpdate(commandLine);
    dropa::platform::keepResponsive();

    dropa::platform::FileLog log;
    dropa::platform::watchCrashes(log);
    log.write("start", "build " __DATE__ " " __TIME__);

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));  // src/app.rc のアイコン
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = L"DropaMainWindow";
    RegisterClassW(&windowClass);

    // 画面の作業領域の8割で開く
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int width = (work.right - work.left) * 8 / 10;
    const int height = (work.bottom - work.top) * 8 / 10;
    HWND window = CreateWindowExW(0, windowClass.lpszClassName, L"Dropa", WS_OVERLAPPEDWINDOW,
                                  CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                                  nullptr, nullptr, instance, nullptr);
    if (!window) return 1;

    dropa::ProjectStore store(dropa::platform::appDataFolder() / L"work");
    dropa::platform::AutoSaveTimer autoSaver(window);
    dropa::WebViewHost view(log);
    dropa::platform::AudioEngine audio(log, dropa::platform::appDataFolder() / L"cache", __DATE__ " " __TIME__);
    dropa::MainViewModel viewModel(store, view, autoSaver, audio,
                                   dropa::platform::standardPlaces(),
                                   dropa::platform::defaultProjectFolder(), log);
    viewModel.setExport(dropa::platform::exportFolder(), dropa::openAudioFile);
    viewModel.setStandardPluginFolders(dropa::platform::standardPluginFolders());
    dropa::platform::Updater updater(log, dropa::platform::appDataFolder() / L"update", DROPA_RELEASE_VERSION,
                                     dropa::platform::isPackaged());
    viewModel.setUpdater(updater);
    dropa::platform::PluginHost plugins(log, dropa::platform::appDataFolder() / L"plugins", window,
                                        dropa::platform::bundledEffectFolder());
    viewModel.setPluginHost(plugins);
    dropa::platform::Trash trash;
    viewModel.setTrash(trash);
    viewModel.setReveal(trash);
    viewModel.clipboardPut = [window](const std::filesystem::path& file) { return dropa::platform::copyFileToClipboard(window, file); };
    viewModel.clipboardMidi = [window] { return dropa::platform::midiOnClipboard(window); };
    AddClipboardFormatListener(window);
    dropa::PanelWindow panel(window, view, log);
    AppContext app{&view, &viewModel, &panel};
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));

    dropa::frame::apply(window);
    ShowWindow(window, showCommand);

    // ウィンドウ操作は View 側で、曲の操作は ViewModel で処理する
    const auto onCommand = [&viewModel, &view, &panel, &updater, &app, window](const std::string& command) {
        if (command == "window ready") return sendWindowState(window, view);
        if (command == "window pickFolder") {
            PostMessageW(window, kPickFolder, 0, 0);
            return;
        }
        if (dropa::frame::runCommand(window, command)) return;
        if (panel.command(command)) return;
        viewModel.handle(command);
        if (viewModel.busy()) startTicking(window, app);
        if (updater.restarting()) PostMessageW(window, WM_CLOSE, 0, 0);
    };
    if (!view.create(window, onCommand)) {
        MessageBoxW(window, dropa::lang::kWebViewMissing, dropa::lang::kAppName, MB_ICONERROR);
        return 1;
    }

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (dropa::platform::PluginEditor::isPlayKey(message)) {
            if (!(message.lParam & (1 << 30))) onCommand(R"({"type":"togglePlay"})");  // 押しっぱなしは1回
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    CoUninitialize();
    return 0;
}
