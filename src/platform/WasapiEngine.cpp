#include <string>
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
constexpr ULONGLONG kPreviewIdle = 30000;  // ミリ秒。試し聞きの出力を開けておく長さ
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
    pressed_ = GetTickCount64();
    soundAfter_ = -1;
    player_.start(kSampleRate, from);
    std::promise<bool> started;
    std::future<bool> result = started.get_future();
    thread_ = std::thread([this, started = std::move(started)]() mutable {
        stream(player_, &playing_, [this] { return quit_.load(); }, std::move(started));
    });
    if (result.get()) return true;
    stop();
    return false;
}

void WasapiEngine::stop() {
    const bool wasRunning = thread_.joinable();
    quit_ = true;
    if (thread_.joinable()) thread_.join();
    playing_ = false;
    // 待つのをやめても、作るのは裏で続ける(次に押した時にすぐ鳴るように)
    if (const std::string report = player_.stallReport(); wasRunning && !report.empty()) log_.write("lookahead", report);
    const long long after = soundAfter_.exchange(-1);
    if (after >= 0 && player_.lookaheadMillis() > 0) {
        log_.write("lookahead", "sound after " + std::to_string(after) + " ms, build " +
                                    std::to_string(player_.lookaheadMillis()) + " ms");
    }
}

bool WasapiEngine::previewIdle() {
    std::lock_guard<std::mutex> lock(previewMutex_);
    if (!previewQuit_ && GetTickCount64() < previewUntil_) return false;
    previewAlive_ = false;
    return true;
}

void WasapiEngine::closePreview() {
    previewQuit_ = true;
    if (previewThread_.joinable()) previewThread_.join();
    previewQuit_ = false;
}

void WasapiEngine::audition(const PlayNote& note, double seconds, Mix mix) {
    bool alive = false;
    {
        std::lock_guard<std::mutex> lock(previewMutex_);
        previewUntil_ = GetTickCount64() + kPreviewIdle;
        alive = previewAlive_;
    }
    if (!alive) {
        if (previewThread_.joinable()) previewThread_.join();
        preview_.metronome().setClickEnabled(false);
        preview_.start(kSampleRate);
    }
    preview_.setMix(std::move(mix));
    preview_.audition(note, seconds);
    if (alive) return;
    {
        std::lock_guard<std::mutex> lock(previewMutex_);
        previewAlive_ = true;
    }
    std::promise<bool> started;
    std::future<bool> result = started.get_future();
    previewThread_ = std::thread([this, started = std::move(started)]() mutable {
        stream(preview_, nullptr, [this] { return previewIdle(); }, std::move(started));
        std::lock_guard<std::mutex> lock(previewMutex_);
        previewAlive_ = false;
    });
    result.get();
}

void WasapiEngine::stream(Player& source, std::atomic<bool>* playing, const std::function<bool()>& finished,
                          std::promise<bool> started) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    {
        Output out;
        const auto start = [&] {
            out = Output{};
            return event && open(out, event) && fill(out, source) && SUCCEEDED(out.client->Start());
        };
        const bool ready = start();
        if (!ready) log_.write("audio", "could not open the default output");
        if (playing) *playing = ready;
        started.set_value(ready);
        if (ready) {
            DWORD taskIndex = 0;
            const HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);  // 音切れを防ぐ
            while (!finished()) {
                WaitForSingleObject(event, 200);
                if (&source == &player_ && soundAfter_ < 0 && source.loading() < 0) {
                    soundAfter_ = static_cast<long long>(GetTickCount64() - pressed_);
                }
                if (finished() || fill(out, source)) continue;
                // 出力先が抜けた・切り替わった: 既定の出力先へつなぎ直す(約3秒まで)
                bool reopened = false;
                for (int attempt = 0; attempt < 10 && !finished() && !reopened; ++attempt) {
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
    if (playing) *playing = false;
    if (event) CloseHandle(event);
    if (com) CoUninitialize();
}

}  // namespace dropa::platform
