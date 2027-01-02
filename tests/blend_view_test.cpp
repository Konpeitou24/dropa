// できた .vst3 を読み込んで、音と画面が動くことを確かめ、画面を画像に書き出す。Windows 専用
//   blend_view_test.exe <DropaBlend.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/effects/blend/BlendPanel.h"
#include "../src/effects/blend/BlendParams.h"
#include "../src/effects/blend/BlendLayout.h"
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
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", blend::params(), blend::kCount, blend::makeDsp, nullptr};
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
        CHECK(size.getWidth() > 100 && size.getHeight() >= 80);  // 低い画面なので高さの下限は80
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

// つまみは上へ引くと回り、2回押すと戻る。ボタンは押して切り替える
static bool interact(fx::Effect& effect, fx::Panel& panel, float w, float h) {
    namespace blend = dropa::fx::blend;
    const blend::BlendLayout at(w, h);
    const blend::Rack rack(effect, {blend::kMix, blend::kTransformer, blend::kSaturation, blend::kPressure, blend::kTrueOut, blend::kAuto});
    const auto value = [&](int id) { return effect.getParamNormalized(id); };
    const auto click = [&](const D2D1_RECT_F& r) {
        panel.press((r.left + r.right) / 2, (r.top + r.bottom) / 2, w, h);
        panel.release();
    };
    for (const auto& k : rack.knobs(at.place)) {
        const double before = value(k.id);
        const float way = before > 0.9 ? 40.0f : -40.0f;  // 右いっぱいの物は下へ引く
        panel.press(k.x, k.y, w, h);
        panel.drag(k.x, k.y + way * at.place.u, w, h, false);
        panel.release();
        CHECK(std::abs(value(k.id) - before) > 0.15);
        panel.doubleClick(k.x, k.y, w, h);
        CHECK(value(k.id) == effect.info().params[k.id].initial);
    }
    // MIX が 0 の間、色付けの3つは動かない
    effect.setParamNormalized(blend::kMix, 0.0);
    const auto colour = rack.knobs(at.place)[1];
    panel.wheel(colour.x, colour.y, w, h, 2.0f, false);
    CHECK(value(colour.id) == 0.0);
    effect.setParamNormalized(blend::kMix, 1.0);
    click(at.bypass);
    CHECK(value(blend::kBypass) == 1.0);
    click(at.bypass);
    CHECK(value(blend::kBypass) == 0.0);
    click(rack.automatic(at.place));
    CHECK(value(blend::kAuto) == 1.0);
    effect.setParamNormalized(blend::kTransformer, 0.4);
    effect.setParamNormalized(blend::kSaturation, 0.25);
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
    const auto panel = fx::blend::makePanel(*effect);
    CHECK(interact(*effect, *panel, static_cast<float>(width), static_cast<float>(height)));
    feed(*effect);
    target->BeginDraw();
    {
        fx::Canvas canvas(d2d.Get(), write.Get(), target.Get());
        for (int n = 0; n < 12; ++n) {
            feed(*effect);
            panel->draw(canvas, static_cast<float>(width), static_cast<float>(height));
        }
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
    const bool ok = load(argv[1]) && picture(folder + L"\\comp.png", 710, 120) &&
                    picture(folder + L"\\comp-small.png", 568, 96) && picture(folder + L"\\comp-wide.png", 1420, 240);
    CoUninitialize();
    std::printf(ok ? "blend_view_test OK\n" : "blend_view_test FAILED\n");
    return ok ? 0 : 1;
}
