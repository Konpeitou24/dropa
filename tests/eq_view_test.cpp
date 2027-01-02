// できた .vst3 を読み込んで、音と画面が動くことを確かめ、画面を画像に書き出す。Windows 専用
//   eq_view_test.exe <DropaEq.vst3 の DLL> <画像を書くフォルダー>
#include <windows.h>

#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/effects/eq/EqMenu.h"
#include "../src/effects/eq/EqPanel.h"
#include "../src/effects/eq/EqParams.h"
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
    static const EffectInfo info{INLINE_UID(1, 2, 3, 4), "Preview", eq::params(), eq::kCount, eq::makeDsp, nullptr};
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

// グラフを押すと点が増え、引くと動き、ホイールで幅が変わり、2回押すと消える
static bool interact(fx::Effect& effect, fx::Panel& panel, float w, float h) {
    namespace eq = dropa::fx::eq;
    eq::Layout at(w, h);
    const float u = at.unit;
    const auto value = [&](int band, int field) { return effect.getParamNormalized(eq::id(band, field)); };
    const auto click = [&](float x, float y) {
        panel.press(x, y, w, h);
        panel.release();
    };
    const auto where = [&](int band) {
        const auto& params = effect.info().params;
        const double hz = params[eq::id(band, eq::kFreq)].plain(value(band, eq::kFreq));
        const double db = params[eq::id(band, eq::kGain)].plain(value(band, eq::kGain));
        const bool flat = eq::typeOf(value(band, eq::kType)) >= eq::kLowCut;
        return D2D1::Point2F(at.x(hz), at.y(flat ? 0.0 : db));
    };
    panel.press(w * 0.15f, h * 0.40f, w, h);
    panel.drag(w * 0.17f, h * 0.34f, w, h, false);
    panel.release();
    CHECK(value(0, eq::kOn) == 1.0 && value(0, eq::kGain) > 0.5);
    click(w * 0.60f, h * 0.62f);
    CHECK(value(1, eq::kOn) == 1.0 && value(1, eq::kFreq) > value(0, eq::kFreq) && value(1, eq::kGain) < 0.5);
    double q = value(1, eq::kQ);
    panel.wheel(where(1).x, where(1).y, w, h, 3.0f, false);
    CHECK(value(1, eq::kQ) > q);
    // 幅のつまみを外へ引くと広がる
    q = value(1, eq::kQ);
    const double octaves = std::asinh(0.5 / effect.info().params[eq::id(1, eq::kQ)].plain(q)) / std::log(2.0);
    const float apart = (std::max)(18 * u, static_cast<float>(octaves / std::log2(1000.0)) * (at.screen.right - at.screen.left));
    panel.press(where(1).x + apart, where(1).y, w, h);
    panel.drag(where(1).x + apart + 40 * u, where(1).y, w, h, false);
    panel.release();
    CHECK(value(1, eq::kQ) < q);
    // 板の Gain を上へ引く。板は点の上に出る
    const auto card = at.card(where(1).x, where(1).y);
    const double gain = value(1, eq::kGain);
    const auto& r = card.values[1];
    panel.press(r.left + 4 * u, r.top + 4 * u, w, h);
    panel.drag(r.left + 4 * u, r.top - 20 * u, w, h, false);
    panel.release();
    CHECK(value(1, eq::kGain) > gain);
    const auto side = at.card(where(1).x, where(1).y).channels[eq::kSide];
    click(side.left + 2 * u, side.top + 2 * u);
    CHECK(eq::channelOf(value(1, eq::kChannel)) == eq::kSide);
    panel.type(27);  // 板を閉じる
    click(w * 0.38f, h * 0.30f);
    CHECK(value(2, eq::kOn) == 1.0);
    panel.doubleClick(where(2).x, where(2).y, w, h);
    panel.release();
    CHECK(value(2, eq::kOn) == 0.0 && value(3, eq::kOn) == 0.0);
    // 右クリックのメニューで High Cut の横から直角を選ぶ
    const auto press = [&](const D2D1_RECT_F& r) { click(r.left + 2 * u, r.top + 2 * u); };
    const float mx = w * 0.40f, my = h * 0.70f;
    eq::Menu menu;
    menu.open(mx, my, false);
    panel.menu(mx, my, w, h);
    press(menu.row(at, 5));
    menu.click(at, menu.row(at, 5).left + 1, menu.row(at, 5).top + 1);
    press(menu.sideRow(at, eq::kBrick));
    CHECK(value(2, eq::kOn) == 1.0 && eq::typeOf(value(2, eq::kType)) == eq::kHighCut);
    CHECK(effect.getParamNormalized(eq::kSlope + 2) == 1.0);
    // 点の上のメニューからは削除できる
    panel.menu(where(2).x, where(2).y, w, h);
    menu.open(where(2).x, where(2).y, true);
    press(menu.row(at, eq::Menu::kDelete));
    CHECK(value(2, eq::kOn) == 0.0);
    panel.menu(mx, my, w, h);
    click(w * 0.05f, h * 0.15f);  // 外を押すと閉じるだけ
    CHECK(value(2, eq::kOn) == 0.0);
    // 目盛りを外へ引くと拡大、ホイールでも変わり、2回押すと戻る
    const auto range = [&] { return eq::kRanges[eq::rangeOf(effect.getParamNormalized(eq::kView))]; };
    CHECK(range() == 6);
    const float sx = at.scale.left + 4 * u, middle = (at.screen.top + at.screen.bottom) / 2, half = middle - at.screen.top;
    panel.press(sx, middle - half * 0.8f, w, h);
    panel.drag(sx, middle - half * 0.4f, w, h, false);  // 数字を内へ引くと広い範囲
    panel.release();
    CHECK(range() == 12);
    panel.wheel(sx, middle, w, h, 1.0f, false);
    CHECK(range() == 9);
    panel.doubleClick(sx, middle, w, h);
    panel.release();
    CHECK(range() == 6);
    click(where(0).x, where(0).y);  // 板を出した絵を撮る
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
    const auto panel = fx::eq::makePanel(*effect);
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
    const bool ok = load(argv[1]) && picture(folder + L"\\eq.png", 860, 520) &&
                    picture(folder + L"\\eq-small.png", 574, 347) && picture(folder + L"\\eq-wide.png", 1500, 640);
    CoUninitialize();
    std::printf(ok ? "eq_view_test OK\n" : "eq_view_test FAILED\n");
    return ok ? 0 : 1;
}
