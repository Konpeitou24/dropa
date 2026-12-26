#include "WasapiEngine.h"

#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace dropa::platform {
namespace {

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr REFERENCE_TIME kBufferDuration = 200000;  // 20ms(100ns 単位)

struct Output {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    UINT32 bufferFrames = 0;
};

// 既定の出力先を開く。形式の変換は Windows に任せる
bool open(Output& out, HANDLE event) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) return false;
    if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device))) return false;
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(out.client.GetAddressOf())))) return false;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = kChannels;
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                        AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    return SUCCEEDED(out.client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kBufferDuration, 0, &format, nullptr)) &&
           SUCCEEDED(out.client->SetEventHandle(event)) &&
           SUCCEEDED(out.client->GetBufferSize(&out.bufferFrames)) &&
           SUCCEEDED(out.client->GetService(IID_PPV_ARGS(&out.render)));
}

// 空いている分だけ書き込む
bool fill(Output& out, Player& source) {
    UINT32 padding = 0;
    if (FAILED(out.client->GetCurrentPadding(&padding))) return false;
    const UINT32 frames = out.bufferFrames - padding;
    if (frames == 0) return true;
    BYTE* data = nullptr;
    if (FAILED(out.render->GetBuffer(frames, &data))) return false;
    // 音を作る側が失敗しても、アプリは落とさずに無音を流して再生を終える
    bool rendered = true;
    try {
        source.render(reinterpret_cast<float*>(data), static_cast<int>(frames), kChannels);
    } catch (...) {
        rendered = false;
    }
    return SUCCEEDED(out.render->ReleaseBuffer(frames, rendered ? 0 : AUDCLNT_BUFFERFLAGS_SILENT)) && rendered;
}

}  // namespace

bool WasapiEngine::play(double from) {
    stop();
    quit_ = false;
    player_.start(kSampleRate, from);
    std::promise<bool> started;
    std::future<bool> result = started.get_future();
    thread_ = std::thread(&WasapiEngine::run, this, std::move(started));
    if (result.get()) return true;
    stop();
    return false;
}

void WasapiEngine::stop() {
    quit_ = true;
    if (thread_.joinable()) thread_.join();
    playing_ = false;
}

void WasapiEngine::run(std::promise<bool> started) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    {
        Output out;
        const auto start = [&] {
            out = Output{};
            return event && open(out, event) && fill(out, player_) && SUCCEEDED(out.client->Start());
        };
        const bool ready = start();
        if (!ready) log_.write("audio", "could not open the default output");
        playing_ = ready;
        started.set_value(ready);
        if (ready) {
            DWORD taskIndex = 0;
            const HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);  // 音切れを防ぐ
            while (!quit_) {
                WaitForSingleObject(event, 200);
                if (quit_ || fill(out, player_)) continue;
                // 出力先が抜けた・切り替わった: 既定の出力先へつなぎ直す(約3秒まで)
                bool reopened = false;
                for (int attempt = 0; attempt < 10 && !quit_ && !reopened; ++attempt) {
                    Sleep(300);
                    reopened = start();
                }
                if (!reopened) {
                    log_.write("audio", "output lost and could not be reopened");
                    break;
                }
            }
            if (out.client) out.client->Stop();
            if (task) AvRevertMmThreadCharacteristics(task);
        }
    }  // COM の後始末より先に出力を解放する
    playing_ = false;
    if (event) CloseHandle(event);
    if (com) CoUninitialize();
}

}  // namespace dropa::platform
