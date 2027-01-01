// できた .vst3 を読み込んで、音と画面が動くことを確かめ、画面を画像に書き出す。Windows 専用
//   effect_test.exe <DropaLimiter.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/effects/limiter/LimiterPanel.h"
#include "../src/effects/limiter/LimiterParams.h"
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
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", limiter::kParams, limiter::kCount, limiter::makeDsp, nullptr};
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
            const float envelope = 1.6f * std::exp(-static_cast<float>(n % 24000) / 5000.0f) + 0.12f;
            left[i] = right[i] = envelope * static_cast<float>(std::sin(n * 0.031));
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
    effect->setParamNormalized(fx::limiter::kThreshold, 17.0 / 24.0);
    Vst::ProcessSetup setup{Vst::kRealtime, Vst::kSample32, 480, 48000.0};
    effect->setupProcessing(setup);
    feed(*effect);
    const auto panel = fx::limiter::makePanel(*effect);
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
    const bool ok = load(argv[1]) && picture(folder + L"\\limiter.png", 760, 460) &&
                    picture(folder + L"\\limiter-small.png", 506, 306) && picture(folder + L"\\limiter-wide.png", 1400, 600);
    CoUninitialize();
    std::printf(ok ? "effect_test OK\n" : "effect_test FAILED\n");
    return ok ? 0 : 1;
}
