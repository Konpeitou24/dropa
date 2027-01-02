#include "PluginEditor.h"

#include <dwmapi.h>

#include "../core/PathText.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

namespace Steinberg {
DEF_CLASS_IID(IPlugViewContentScaleSupport)
}

using namespace Steinberg;

namespace dropa::platform {
namespace {
constexpr wchar_t kClass[] = L"DropaPluginWindow";
constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
}  // namespace

std::unique_ptr<PluginEditor> PluginEditor::open(HWND owner, std::shared_ptr<vst3::Instrument> instrument,
                                                 const std::string& title, std::function<void()> closed) {
    std::unique_ptr<PluginEditor> editor(new PluginEditor);
    editor->instrument_ = std::move(instrument);
    editor->view_ = editor->instrument_->createView();
    if (!editor->view_ || editor->view_->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) return nullptr;

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = proc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.hIcon = LoadIconW(windowClass.hInstance, MAKEINTRESOURCEW(1));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = kClass;
    RegisterClassW(&windowClass);  // 2回目は失敗するだけ

    const bool resizable = editor->view_->canResize() == kResultTrue;
    const DWORD style = kStyle | (resizable ? WS_THICKFRAME | WS_MAXIMIZEBOX : 0);
    editor->window_ = CreateWindowExW(0, kClass, fromUtf8(title).wstring().c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
                                      640, 480, owner, nullptr, windowClass.hInstance, nullptr);
    if (!editor->window_) return nullptr;
    SetWindowLongPtrW(editor->window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(editor.get()));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(editor->window_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    editor->view_->setFrame(editor.get());
    IPlugViewContentScaleSupport* scale = nullptr;
    if (editor->view_->queryInterface(IPlugViewContentScaleSupport::iid, reinterpret_cast<void**>(&scale)) == kResultOk && scale) {
        scale->setContentScaleFactor(GetDpiForWindow(editor->window_) / 96.0f);
        scale->release();
    }
    ViewRect size{};
    if (editor->view_->getSize(&size) == kResultOk) editor->fit(size);
    if (editor->view_->attached(editor->window_, kPlatformTypeHWND) != kResultOk) return nullptr;
    if (editor->view_->getSize(&size) == kResultOk) editor->fit(size);  // 付けてから大きさが決まる音源もある
    editor->closed_ = std::move(closed);
    ShowWindow(editor->window_, SW_SHOW);
    return editor;
}

bool PluginEditor::isPlayKey(const MSG& message) {
    if (message.message != WM_KEYDOWN || message.wParam != VK_SPACE || !message.hwnd) return false;
    for (const int key : {VK_CONTROL, VK_MENU, VK_SHIFT}) {
        if (GetKeyState(key) < 0) return false;
    }
    wchar_t name[32]{};
    GetClassNameW(GetAncestor(message.hwnd, GA_ROOT), name, 32);
    if (lstrcmpW(name, kClass) != 0) return false;
    GetClassNameW(message.hwnd, name, 32);
    return lstrcmpiW(name, L"Edit") != 0;
}

PluginEditor::~PluginEditor() {
    closed_ = nullptr;
    close();
    if (view_) view_->release();  // 付ける前に失敗した時
}

void PluginEditor::raise() {
    if (!window_) return;
    if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
    SetForegroundWindow(window_);
}

void PluginEditor::close() {
    if (!window_) return;
    const HWND window = window_;
    window_ = nullptr;
    if (view_) {
        view_->setFrame(nullptr);
        view_->removed();
        view_->release();
        view_ = nullptr;
    }
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    DestroyWindow(window);
    if (closed_) closed_();
}

void PluginEditor::fit(const ViewRect& size) {
    RECT rect{0, 0, size.right - size.left, size.bottom - size.top};
    if (rect.right <= 0 || rect.bottom <= 0) return;
    AdjustWindowRectExForDpi(&rect, static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE)), FALSE, 0,
                             GetDpiForWindow(window_));
    fitting_ = true;
    SetWindowPos(window_, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    fitting_ = false;
}

tresult PLUGIN_API PluginEditor::queryInterface(const TUID iid, void** object) {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, IPlugFrame::iid)) {
        *object = static_cast<IPlugFrame*>(this);
        return kResultOk;
    }
    *object = nullptr;
    return kNoInterface;
}

tresult PLUGIN_API PluginEditor::resizeView(IPlugView* view, ViewRect* size) {
    if (!window_ || view != view_ || !size) return kInvalidArgument;
    fit(*size);
    view_->onSize(size);
    return kResultOk;
}

LRESULT CALLBACK PluginEditor::proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* editor = reinterpret_cast<PluginEditor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (editor && message == WM_CLOSE) {
        editor->close();
        return 0;
    }
    if (editor && message == WM_SIZE && !editor->fitting_ && editor->view_ && wParam != SIZE_MINIMIZED) {
        ViewRect size{0, 0, LOWORD(lParam), HIWORD(lParam)};
        editor->view_->onSize(&size);
    }
    if (editor && message == WM_SETFOCUS) {
        if (const HWND child = GetWindow(window, GW_CHILD)) SetFocus(child);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace dropa::platform
