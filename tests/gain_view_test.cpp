// できた DropaGain.vst3 を読み込んで画面を開き閉じし、画面を画像に書き出す。Windows 専用
//   gain_view_test.exe <DropaGain.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/core/Effect.h"
#include "../src/effects/gain/GainPanel.h"
#include "../src/effects/gain/GainParams.h"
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
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", gain::kParams, gain::kCount, gain::makeDsp, nullptr};
    return info;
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
    // 本体が曲に残す ID と同じこと
    std::string id;
    for (int i = 0; i < 16; ++i) {
        char two[3];
        std::snprintf(two, sizeof(two), "%02X", static_cast<unsigned char>(info.cid[i]));
        id += two;
    }
    CHECK(id == dropa::kGainClassId);
    Vst::IEditController* controller = nullptr;
    CHECK(factory->createInstance(info.cid, reinterpret_cast<FIDString>(Vst::IEditController::iid.toTUID()),
                                  reinterpret_cast<void**>(&controller)) == kResultOk);
    IPlugView* view = controller->createView(Vst::ViewType::kEditor);
    CHECK(view);
    const HWND parent = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, 0, 0, 600, 700, nullptr, nullptr, nullptr, nullptr);
    CHECK(parent);
    for (int round = 0; round < 2; ++round) {
        CHECK(view->attached(parent, kPlatformTypeHWND) == kResultOk);
        ViewRect size(0, 0, 100, 100);
        view->checkSizeConstraint(&size);
        view->onSize(&size);
        const HWND child = GetWindow(parent, GW_CHILD);
        CHECK(child);
        SendMessageW(child, WM_PAINT, 0, 0);
        // 数字の欄を押して「-6」と打つ
        const int w = size.getWidth(), h = size.getHeight();
        const float unit = (std::min)(w / 300.0f, h / 380.0f);
        SendMessageW(child, WM_LBUTTONDOWN, 0, MAKELPARAM(w / 2, h - static_cast<int>(45 * unit)));
        SendMessageW(child, WM_LBUTTONUP, 0, 0);
        SendMessageW(child, WM_CHAR, L'-', 0);
        SendMessageW(child, WM_CHAR, L'6', 0);
        SendMessageW(child, WM_CHAR, L'\r', 0);
        CHECK(std::fabs(controller->getParamNormalized(0) - 0.375) < 1e-9);
        CHECK(view->removed() == kResultOk);
    }
    view->release();
    controller->release();
    DestroyWindow(parent);
    FreeLibrary(module);
    return true;
}

static bool picture(const std::wstring& path, UINT width, UINT height, int listen = 0) {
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

    // +6 dB で音を通した所を描く
    fx::Effect* effect = new fx::Effect(fx::effectInfo());
    effect->setParamNormalized(fx::gain::kGain, 0.625);
    std::vector<float> left(4800), right(4800);
    for (int i = 0; i < 4800; ++i) left[i] = right[i] = 0.35f * static_cast<float>(std::sin(i * 0.031));
    float* channels[2] = {left.data(), right.data()};
    Vst::AudioBusBuffers bus;
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;
    Vst::ProcessData data;
    data.numSamples = 4800;
    data.numInputs = data.numOutputs = 1;
    data.inputs = data.outputs = &bus;
    effect->process(data);
    const auto panel = fx::gain::makePanel(*effect);
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    const float unit = (std::min)(w / 300.0f, h / 380.0f);
    if (listen > 0) {  // AUTO を押して、listen 回ぶん(0.1 秒ずつ)聞かせる
        panel->press(w / 2 + 65 * unit, h - 45 * unit, w, h);
        panel->release();
        const std::vector<float> tone = [] {
            std::vector<float> v(4800);
            for (int i = 0; i < 4800; ++i) v[i] = 0.35f * static_cast<float>(std::sin(i * 0.031));
            return v;
        }();
        for (int i = 0; i < listen; ++i) {
            left = right = tone;  // その場で書き換わるので、毎回入れ直す
            effect->process(data);
        }
    }
    for (int i = 0; i < 60; ++i) {  // 聞き終えていれば、つまみが動き切る
        target->BeginDraw();
        {
            fx::Canvas canvas(d2d.Get(), write.Get(), target.Get());
            panel->draw(canvas, w, h);
        }
        CHECK(SUCCEEDED(target->EndDraw()));
    }
    // 大きさ 0.35 の正弦波は RMS -12.1 dB なので、-18 dB へは -5.9 dB
    const double want = listen >= 30 ? fx::gain::gainValue(-5.9) : 0.625;
    CHECK(std::fabs(effect->getParamNormalized(fx::gain::kGain) - want) < 0.003);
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
    const bool ok = load(argv[1]) && picture(folder + L"\\gain.png", 300, 380) && picture(folder + L"\\gain-small.png", 200, 254) &&
                    picture(folder + L"\\gain-wide.png", 900, 500) &&
                    picture(folder + L"\\gain-auto.png", 300, 380, 15) && picture(folder + L"\\gain-done.png", 300, 380, 35);
    CoUninitialize();
    std::printf(ok ? "gain_view_test OK\n" : "gain_view_test FAILED\n");
    return ok ? 0 : 1;
}
