// できた .vst3 を読み込んで、音と画面が動くことを確かめ、画面を画像に書き出す。Windows 専用
//   sub_view_test.exe <DropaSub.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/effects/sub/SubPanel.h"
#include "../src/effects/sub/SubParams.h"
#include "pluginterfaces/base/ipluginbase.h"

using namespace Steinberg;
namespace fx = dropa::fx;
using fx::ComPtr;

#define CHECK(x)                                                      \
    do {                                                              \
        if (!(x)) {                                                   \
            std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); \
            return false;                                             \
        }                                                             \
    } while (false)

const fx::EffectInfo& fx::effectInfo() {
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", sub::params(), sub::kCount, sub::makeDsp, nullptr};
    return info;
}

// 4分音符ごとに強く鳴る音を流し込む
static void feed(Vst::IAudioProcessor& processor) {
    std::vector<float> left(480), right(480);
    float* channels[2] = {left.data(), right.data()};
    Vst::AudioBusBuffers in, out;
    in.numChannels = out.numChannels = 2;
    in.channelBuffers32 = out.channelBuffers32 = channels;
    Vst::ProcessData data;
    data.numSamples = 480;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;
    for (int block = 0; block < 260; ++block) {
        for (int i = 0; i < 480; ++i) {
            const int n = block * 480 + i;
            const float envelope = 0.7f;
            left[i] = right[i] = envelope * static_cast<float>(std::sin(n * 0.010472));
        }
        processor.process(data);
    }
}

static bool load(const wchar_t* path) {
    const HMODULE module = LoadLibraryW(path);
    CHECK(module);
    using GetFactory = IPluginFactory*(PLUGIN_API*)();
    const auto get = reinterpret_cast<GetFactory>(reinterpret_cast<void*>(GetProcAddress(module, "GetPluginFactory")));
    CHECK(get);
    IPluginFactory* factory = get();
    PClassInfo info;
    CHECK(factory->getClassInfo(0, &info) == kResultOk);
    Vst::IEditController* controller = nullptr;
    CHECK(factory->createInstance(info.cid, reinterpret_cast<FIDString>(Vst::IEditController::iid.toTUID()),
                                  reinterpret_cast<void**>(&controller)) == kResultOk);
    IPlugView* view = controller->createView(Vst::ViewType::kEditor);
    CHECK(view);
    const HWND parent = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, 0, 0, 900, 600, nullptr, nullptr, nullptr, nullptr);
    CHECK(parent);
    // 開いて、描いて、大きさを変えて、閉じる。2回繰り返しても落ちない
    for (int round = 0; round < 2; ++round) {
        CHECK(view->attached(parent, kPlatformTypeHWND) == kResultOk);
        ViewRect size(0, 0, 100, 100);
        view->checkSizeConstraint(&size);
        CHECK(size.getWidth() > 100 && size.getHeight() > 100);
        view->onSize(&size);
        const HWND child = GetWindow(parent, GW_CHILD);
        CHECK(child);
        SendMessageW(child, WM_PAINT, 0, 0);
        SendMessageW(child, WM_LBUTTONDOWN, 0, MAKELPARAM(size.getWidth() / 3, size.getHeight() / 2));
        SendMessageW(child, WM_MOUSEMOVE, 0, MAKELPARAM(size.getWidth() / 3, size.getHeight() / 3));
        CHECK(view->removed() == kResultOk);
    }
    view->release();
    controller->release();
    DestroyWindow(parent);
    FreeLibrary(module);
    return true;
}

// つまみは押した所へ寄り、引くと動き、2回押すと戻る。ボタンは押すたびに切り替わる
static bool interact(fx::Effect& effect, fx::Panel& panel, float w, float h) {
    namespace sub = dropa::fx::sub;
    const float u = (std::min)(w / 760.0f, h / 300.0f), left = (w - 760 * u) / 2, top = (h - 300 * u) / 2;
    const auto x = [&](float v) { return left + v * u; };
    const auto y = [&](float v) { return top + v * u; };
    const auto value = [&](int id) { return effect.getParamNormalized(id); };
    const auto click = [&](float px, float py) {
        panel.press(px, py, w, h);
        panel.release();
    };
    click(x(52), y(221));
    CHECK(value(sub::kLevel) == 0.0);
    panel.press(x(100), y(221), w, h);
    panel.drag(x(400), y(221), w, h, false);
    panel.release();
    CHECK(value(sub::kLevel) == 1.0);
    panel.doubleClick(x(100), y(221), w, h);
    CHECK(value(sub::kLevel) == 0.5);
    panel.wheel(x(100), y(221), w, h, 2.0f, false);
    CHECK(value(sub::kLevel) > 0.59 && value(sub::kLevel) < 0.61);
    click(x(500), y(221));
    CHECK(value(sub::kBoost) > 0.4 && value(sub::kBoost) < 0.7);
    click(x(688), y(221));
    CHECK(value(sub::kBypass) == 1.0);
    click(x(688), y(221));
    CHECK(value(sub::kBypass) == 0.0);
    return true;
}

static bool picture(const std::wstring& path, UINT width, UINT height) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> write;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.GetAddressOf()))));
    CHECK(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf())));
    CHECK(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(write.GetAddressOf()))));
    ComPtr<IWICBitmap> bitmap;
    CHECK(SUCCEEDED(wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bitmap.GetAddressOf())));
    ComPtr<ID2D1RenderTarget> target;
    auto props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = 96.0f;
    CHECK(SUCCEEDED(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), props, target.GetAddressOf())));

    fx::Effect* effect = new fx::Effect(fx::effectInfo());
    Vst::ProcessSetup setup{Vst::kRealtime, Vst::kSample32, 480, 48000.0};
    effect->setupProcessing(setup);
    const auto panel = fx::sub::makePanel(*effect);
    CHECK(interact(*effect, *panel, static_cast<float>(width), static_cast<float>(height)));
    feed(*effect);
    target->BeginDraw();
    {
        fx::Canvas canvas(d2d.Get(), write.Get(), target.Get());
        panel->draw(canvas, static_cast<float>(width), static_cast<float>(height));
    }
    CHECK(SUCCEEDED(target->EndDraw()));
    effect->release();

    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    CHECK(SUCCEEDED(wic->CreateStream(stream.GetAddressOf())));
    CHECK(SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)));
    CHECK(SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf())));
    CHECK(SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)));
    CHECK(SUCCEEDED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr)));
    CHECK(SUCCEEDED(frame->Initialize(nullptr)));
    CHECK(SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)));
    CHECK(SUCCEEDED(frame->Commit()));
    CHECK(SUCCEEDED(encoder->Commit()));
    return true;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring folder = argv[2];
    const bool ok = load(argv[1]) && picture(folder + L"\\sub.png", 760, 300) &&
                    picture(folder + L"\\sub-small.png", 480, 190) && picture(folder + L"\\sub-wide.png", 1500, 500);
    CoUninitialize();
    std::printf(ok ? "sub_view_test OK\n" : "sub_view_test FAILED\n");
    return ok ? 0 : 1;
}
