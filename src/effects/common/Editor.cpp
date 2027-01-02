// エフェクトの画面の窓。大きさは自由に変えられ、中身は割合で並ぶ
#include <windowsx.h>

#include <cmath>
#include <cstring>

#include "Effect.h"
#include "Panel.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

namespace dropa::fx {
namespace {

constexpr UINT_PTR kTimer = 1;

HINSTANCE moduleHandle() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&moduleHandle), &module);
    return module;
}

class Editor : public IPlugView, public IPlugViewContentScaleSupport {
public:
    Editor(Effect& effect, std::unique_ptr<Panel> panel, int width, int height)
        : effect_(effect), panel_(std::move(panel)), baseWidth_(width), baseHeight_(height) {
        effect_.addRef();
        const HDC screen = GetDC(nullptr);
        scale_ = screen ? static_cast<float>(GetDeviceCaps(screen, LOGPIXELSX)) / 96.0f : 1.0f;
        if (screen) ReleaseDC(nullptr, screen);
        rect_ = ViewRect(0, 0, scaled(baseWidth_), scaled(baseHeight_));
    }
    virtual ~Editor() {
        close();
        effect_.release();
    }

    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override {
        using namespace FUnknownPrivate;
        *object = nullptr;
        if (iidEqual(iid, FUnknown::iid) || iidEqual(iid, IPlugView::iid))
            *object = static_cast<IPlugView*>(this);
        else if (iidEqual(iid, IPlugViewContentScaleSupport::iid))
            *object = static_cast<IPlugViewContentScaleSupport*>(this);
        else
            return kNoInterface;
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++refs_; }
    uint32 PLUGIN_API release() override {
        const uint32 left = --refs_;
        if (left == 0) delete this;
        return left;
    }

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override {
        if (isPlatformTypeSupported(type) != kResultTrue || window_) return kResultFalse;
        WNDCLASSEXW wc{sizeof(wc)};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &Editor::procedure;
        wc.hInstance = moduleHandle();
        // 同じプロセスに何本読み込まれても名前がぶつからないように、読み込み位置を入れる
        swprintf_s(className_, L"DropaFx-%p", static_cast<void*>(wc.hInstance));
        wc.lpszClassName = className_;
        RegisterClassExW(&wc);
        window_ = CreateWindowExW(0, className_, L"", WS_CHILD | WS_VISIBLE, 0, 0, rect_.getWidth(), rect_.getHeight(),
                                  static_cast<HWND>(parent), nullptr, wc.hInstance, this);
        if (!window_) return kResultFalse;
        SetTimer(window_, kTimer, 16, nullptr);
        return kResultOk;
    }
    tresult PLUGIN_API removed() override {
        close();
        return kResultOk;
    }
    tresult PLUGIN_API onWheel(float) override { return kResultFalse; }
    tresult PLUGIN_API onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API getSize(ViewRect* size) override {
        if (!size) return kInvalidArgument;
        *size = rect_;
        return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* size) override {
        if (!size) return kInvalidArgument;
        rect_ = *size;
        if (window_) SetWindowPos(window_, nullptr, 0, 0, rect_.getWidth(), rect_.getHeight(), SWP_NOMOVE | SWP_NOZORDER);
        return kResultOk;
    }
    tresult PLUGIN_API onFocus(TBool) override { return kResultOk; }
    tresult PLUGIN_API setFrame(IPlugFrame* frame) override {
        frame_ = frame;
        return kResultOk;
    }
    tresult PLUGIN_API canResize() override { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override {
        if (!r) return kInvalidArgument;
        const int minWidth = scaled(baseWidth_ * 2 / 3), minHeight = scaled(baseHeight_ * 2 / 3);
        if (r->getWidth() < minWidth) r->right = r->left + minWidth;
        if (r->getHeight() < minHeight) r->bottom = r->top + minHeight;
        return kResultTrue;
    }
    tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) override {
        if (!(factor > 0.0f) || std::abs(factor - scale_) < 0.001f) return kResultOk;
        const float ratio = factor / scale_;
        scale_ = factor;
        ViewRect next(0, 0, static_cast<int32>(rect_.getWidth() * ratio), static_cast<int32>(rect_.getHeight() * ratio));
        if (frame_) frame_->resizeView(this, &next);
        onSize(&next);
        return kResultOk;
    }

private:
    int scaled(int value) const { return static_cast<int>(value * scale_); }

    void close() {
        if (!window_) return;
        if (GetCapture() == window_) ReleaseCapture();
        panel_->release();
        KillTimer(window_, kTimer);
        DestroyWindow(window_);
        window_ = nullptr;
        target_.Reset();
        UnregisterClassW(className_, moduleHandle());
    }

    void paint() {
        PAINTSTRUCT ps;
        BeginPaint(window_, &ps);
        RECT client;
        GetClientRect(window_, &client);
        const D2D1_SIZE_U size = D2D1::SizeU(client.right, client.bottom);
        if (!factory_) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf());
        if (!write_)
            DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(write_.GetAddressOf()));
        if (factory_ && write_ && !target_) {
            auto props = D2D1::RenderTargetProperties();
            props.dpiX = props.dpiY = 96.0f;  // 座標は画素のまま扱う
            factory_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(window_, size), target_.GetAddressOf());
        }
        if (target_ && size.width > 0 && size.height > 0) {
            target_->Resize(size);
            target_->BeginDraw();
            {
                Canvas canvas(factory_.Get(), write_.Get(), target_.Get());
                panel_->draw(canvas, static_cast<float>(size.width), static_cast<float>(size.height));
            }
            if (target_->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) target_.Reset();
        }
        EndPaint(window_, &ps);
    }

    LRESULT handle(UINT message, WPARAM wp, LPARAM lp) {
        RECT client;
        GetClientRect(window_, &client);
        const float w = static_cast<float>(client.right), h = static_cast<float>(client.bottom);
        const float x = static_cast<float>(GET_X_LPARAM(lp)), y = static_cast<float>(GET_Y_LPARAM(lp));
        const bool fine = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        switch (message) {
            case WM_PAINT: paint(); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_TIMER: InvalidateRect(window_, nullptr, FALSE); return 0;
            case WM_LBUTTONDOWN:
                SetFocus(window_);  // 数字を打ち込めるように
                SetCapture(window_);
                panel_->press(x, y, w, h);
                return 0;
            case WM_RBUTTONDOWN:
                if (GetCapture() == window_) return 0;  // 引いている間は受けない
                SetFocus(window_);
                panel_->menu(x, y, w, h);
                InvalidateRect(window_, nullptr, FALSE);
                return 0;
            case WM_CHAR: panel_->type(static_cast<wchar_t>(wp)); return 0;
            case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
            case WM_LBUTTONDBLCLK: panel_->doubleClick(x, y, w, h); return 0;
            case WM_MOUSEMOVE:
                if (GetCapture() == window_) panel_->drag(x, y, w, h, fine);
                else panel_->hover(x, y, w, h);
                return 0;
            case WM_LBUTTONUP:
                if (GetCapture() == window_) ReleaseCapture();
                return 0;
            case WM_CAPTURECHANGED: panel_->release(); return 0;
            case WM_MOUSEWHEEL: {
                POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                ScreenToClient(window_, &p);
                panel_->wheel(static_cast<float>(p.x), static_cast<float>(p.y), w, h,
                              static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA, fine);
                return 0;
            }
            case WM_SETCURSOR: {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(window_, &p);
                SetCursor(LoadCursorW(nullptr, panel_->cursor(static_cast<float>(p.x), static_cast<float>(p.y), w, h)));
                return TRUE;
            }
            default: return DefWindowProcW(window_, message, wp, lp);
        }
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) {
            auto* self = static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->window_ = window;
        }
        auto* self = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self || !self->window_) return DefWindowProcW(window, message, wp, lp);
        return self->handle(message, wp, lp);
    }

    Effect& effect_;
    std::unique_ptr<Panel> panel_;
    int baseWidth_, baseHeight_;
    float scale_ = 1.0f;
    ViewRect rect_;
    HWND window_ = nullptr;
    wchar_t className_[40] = {};
    IPlugFrame* frame_ = nullptr;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> write_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    std::atomic<uint32> refs_{1};
};

}  // namespace

IPlugView* makeEditor(Effect& effect, std::unique_ptr<Panel> panel, int width, int height) {
    return new Editor(effect, std::move(panel), width, height);
}

}  // namespace dropa::fx
