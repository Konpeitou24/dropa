// できた .vst3 を読み込んで、音と画面が動くことを確かめ、画面を画像に書き出す。Windows 専用
//   comp76_view_test.exe <Dropa76Comp.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/effects/comp76/Comp76Panel.h"
#include "../src/effects/comp76/Comp76Params.h"
#include "../src/effects/comp76/Comp76Layout.h"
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
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", comp76::params(), comp76::kCount, comp76::makeDsp, nullptr};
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

// つまみは上へ引くと回り、2回押すと戻る。ボタンは押して切り替える
static bool interact(fx::Effect& effect, fx::Panel& panel, float w, float h) {
    namespace comp = dropa::fx::comp76;
    const comp::Layout at(w, h);
    const auto value = [&](int id) { return effect.getParamNormalized(id); };
    const auto click = [&](const D2D1_RECT_F& r) {
        panel.press((r.left + r.right) / 2, (r.top + r.bottom) / 2, w, h);
        panel.release();
    };
    const dropa::fx::blend::Rack rack(effect, {comp::kMix, comp::kTransformer, comp::kSaturation, comp::kPressure, comp::kTrueOut, comp::kAuto});
    const auto lower = rack.knobs(at.place());
    // MIX が 0 の間、色付けの3つは動かない
    for (int i = 1; i <= 3; ++i) {
        const auto k = lower[i];
        panel.press(k.x, k.y, w, h);
        panel.drag(k.x, k.y - 40 * at.u, w, h, false);
        panel.release();
        panel.wheel(k.x, k.y, w, h, 2.0f, false);
        CHECK(value(k.id) == 0.0);
    }
    std::vector<dropa::fx::hw::Knob> all(at.knobs.begin(), at.knobs.end());
    all.insert(all.end(), lower.begin(), lower.end());
    for (const auto& k : all) {
        if (k.id >= comp::kTransformer && k.id <= comp::kPressure) effect.setParamNormalized(comp::kMix, 0.5);
        const double before = value(k.id);
        panel.press(k.x, k.y, w, h);
        panel.drag(k.x, k.y - 40 * at.u, w, h, false);
        panel.release();
        CHECK(value(k.id) > before + 0.15);
        panel.doubleClick(k.x, k.y, w, h);
        CHECK(value(k.id) == effect.info().params[k.id].initial);
        const float steps = effect.info().params[k.id].initial > 0 ? -2.0f : 2.0f;
        panel.wheel(k.x, k.y, w, h, steps, false);
        CHECK(value(k.id) != effect.info().params[k.id].initial);
        panel.doubleClick(k.x, k.y, w, h);
    }
    effect.setParamNormalized(comp::kMix, 0.0);
    click(rack.automatic(at.place()));
    CHECK(value(comp::kAuto) == 1.0);
    for (int r = comp::kRatios - 1; r >= 0; --r) {
        click(at.ratios[r]);
        CHECK(comp::ratioOf(value(comp::kRatio)) == r);
    }
    // METER: 押した物が掛かる。回すと1つずつ
    const auto tap = [&](int i) { click(at.meters[i]); };
    tap(1);
    CHECK(value(comp::kView) == 0.5 && value(comp::kBypass) == 0.0);
    tap(2);
    CHECK(value(comp::kView) == 1.0);
    tap(3);
    CHECK(value(comp::kBypass) == 1.0);
    tap(0);
    CHECK(value(comp::kView) == 0.0 && value(comp::kBypass) == 0.0);
    panel.wheel(at.meters[0].left + 2, at.meters[0].top + 2, w, h, -1.0f, false);
    CHECK(value(comp::kView) == 0.5);
    tap(0);
    // 絵は、深めに掛けて全押しにした所を撮る
    click(at.ratios[comp::kAll]);
    const auto& in = at.knobs[0];
    panel.press(in.x, in.y, w, h);
    panel.drag(in.x, in.y - 40 * at.u, w, h, false);
    panel.release();
    effect.setParamNormalized(comp::kMix, 0.35);
    effect.setParamNormalized(comp::kTransformer, 0.4);
    effect.setParamNormalized(comp::kSaturation, 0.25);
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
    const auto panel = fx::comp76::makePanel(*effect);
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
    const bool ok = load(argv[1]) && picture(folder + L"\\comp.png", 710, 290) &&
                    picture(folder + L"\\comp-small.png", 568, 232) && picture(folder + L"\\comp-wide.png", 1420, 580);
    CoUninitialize();
    std::printf(ok ? "comp76_view_test OK\n" : "comp76_view_test FAILED\n");
    return ok ? 0 : 1;
}
