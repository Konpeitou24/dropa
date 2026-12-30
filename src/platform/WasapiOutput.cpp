#include "AudioOutput.h"
#include "WasapiInput.h"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <ksmedia.h>
#include <initguid.h>  // 下の PKEY の実体を、このファイルに置く
#include <functiondiscoverykeys_devpkey.h>  // mmdeviceapi.h より後に
#include <shellapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

#include "../core/SampleFormat.h"

using Microsoft::WRL::ComPtr;

namespace dropa::platform {

std::string utf8(const wchar_t* text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    out.pop_back();
    return out;
}

std::wstring wide(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 1) return {};
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    out.pop_back();
    return out;
}

bool waitAndDispatch(HANDLE event, DWORD milliseconds) {
    const DWORD count = event ? 1 : 0;
    const DWORD result = MsgWaitForMultipleObjects(count, &event, FALSE, milliseconds, QS_ALLINPUT);
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return count == 1 && result == WAIT_OBJECT_0;
}

namespace {

constexpr int kDefaultRate = 48000;
constexpr int kDefaultFrames = 960;  // 20ms
constexpr REFERENCE_TIME kSecond = 10000000;  // 100ns 単位

std::string deviceId(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id))) return {};
    const std::string out = utf8(id);
    CoTaskMemFree(id);
    return out;
}

// id の機器。無ければ(抜かれた等)既定の出力
ComPtr<IMMDevice> findDevice(const std::string& id) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) return device;
    DWORD state = 0;
    if (!id.empty() && SUCCEEDED(devices->GetDevice(wide(id).c_str(), &device)) && SUCCEEDED(device->GetState(&state)) &&
        state == DEVICE_STATE_ACTIVE) {
        return device;
    }
    device.Reset();
    devices->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    return device;
}

WAVEFORMATEXTENSIBLE stereo(int rate, SampleFormat format) {
    const int container = bytesOf(format) * 8;
    const bool real = format == SampleFormat::Float32;
    WAVEFORMATEXTENSIBLE wave{};
    wave.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    wave.Format.nChannels = 2;
    wave.Format.nSamplesPerSec = static_cast<DWORD>(rate);
    wave.Format.wBitsPerSample = static_cast<WORD>(container);
    wave.Format.nBlockAlign = static_cast<WORD>(2 * container / 8);
    wave.Format.nAvgBytesPerSec = wave.Format.nSamplesPerSec * wave.Format.nBlockAlign;
    wave.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    wave.Samples.wValidBitsPerSample = static_cast<WORD>(format == SampleFormat::Int24in32 ? 24 : container);
    wave.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    wave.SubFormat = real ? KSDATAFORMAT_SUBTYPE_IEEE_FLOAT : KSDATAFORMAT_SUBTYPE_PCM;
    return wave;
}

class WasapiOutput : public AudioOutput {
public:
    explicit WasapiOutput(bool exclusive) : exclusive_(exclusive) {}
    ~WasapiOutput() override {
        if (client_) client_->Stop();
        render_.Reset();
        client_.Reset();
        if (event_) CloseHandle(event_);
    }

    bool open(const AudioConfig& config, Render render, AudioStatus& status) override {
        source_ = std::move(render);
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        device_ = findDevice(config.device);
        if (!event_ || !device_ || !activate()) return false;
        status.device = deviceId(device_.Get());
        if (!(exclusive_ ? openExclusive(config, status) : openShared(config, status))) return false;
        if (FAILED(client_->SetEventHandle(event_)) || FAILED(client_->GetBufferSize(&bufferFrames_)) ||
            FAILED(client_->GetService(IID_PPV_ARGS(&render_)))) {
            return false;
        }
        scratch_.resize(static_cast<std::size_t>(bufferFrames_) * 2);
        REFERENCE_TIME latency = 0;
        client_->GetStreamLatency(&latency);
        status.rate = rate_;
        status.frames = static_cast<int>(period_ ? period_ : bufferFrames_);
        status.latencyMs = status.frames * 1000.0 / rate_ + latency * 1000.0 / kSecond;
        return fill() && SUCCEEDED(client_->Start());
    }

    bool pump(DWORD milliseconds) override { return !waitAndDispatch(event_, milliseconds) || fill(); }

    int openInput(const AudioConfig& config, double& latencyMs) override {
        input_ = std::make_unique<WasapiInput>();
        if (!input_->open(config.input, rate_, latencyMs)) input_.reset();
        return input_ ? 2 : 0;
    }
    void closeInput() override { input_.reset(); }
    void readInput(std::vector<float>& into) override {
        if (input_) input_->read(into);
    }

    void showPanel() override { ShellExecuteW(nullptr, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL); }

private:
    bool activate() {
        client_.Reset();
        return SUCCEEDED(device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(client_.GetAddressOf())));
    }

    // 共有: 既定より小さいバッファは、Windows の低遅延の仕組み(IAudioClient3)を使う
    bool openShared(const AudioConfig& config, AudioStatus& status) {
        const int wanted = config.rate ? config.rate : kDefaultRate;
        const int frames = config.frames ? config.frames : kDefaultFrames;
        const bool low = openLowLatency(config, frames, status);
        status.sizes.insert(status.sizes.end(), {kDefaultFrames, 1920, 4800});
        if (low) return true;
        if (!activate()) return false;
        rate_ = wanted;
        format_ = SampleFormat::Float32;
        channels_ = 2;
        period_ = 0;
        status.rates = {rate_};
        const WAVEFORMATEXTENSIBLE wave = stereo(rate_, format_);
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        return SUCCEEDED(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags,
                                             kSecond * (std::max)(frames, kDefaultFrames / 2) / rate_, 0, &wave.Format,
                                             nullptr));
    }

    bool openLowLatency(const AudioConfig& config, int frames, AudioStatus& status) {
        ComPtr<IAudioClient3> modern;
        WAVEFORMATEX* mix = nullptr;
        if (FAILED(client_.As(&modern)) || FAILED(client_->GetMixFormat(&mix))) return false;
        UINT32 standard = 0, step = 0, least = 0, most = 0;
        bool opened = false;
        // ミックスの形式が float の時だけ使う(Windows はふつうこれ)
        const bool real = mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                          (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
                           reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
        if (real && mix->wBitsPerSample == 32 && mix->nChannels >= 2 &&
            SUCCEEDED(modern->GetSharedModeEnginePeriod(mix, &standard, &step, &least, &most)) && step > 0) {
            for (UINT32 size = least; size < standard; size *= 2) status.sizes.push_back(static_cast<int>(size));
            status.sizes.push_back(static_cast<int>(standard));
            const bool sameRate = !config.rate || config.rate == static_cast<int>(mix->nSamplesPerSec);
            if (sameRate && frames < kDefaultFrames) {
                const UINT32 period = std::clamp((static_cast<UINT32>(frames) + step / 2) / step * step, least, most);
                opened = SUCCEEDED(modern->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, period, mix, nullptr));
                if (opened) {
                    rate_ = static_cast<int>(mix->nSamplesPerSec);
                    channels_ = mix->nChannels;
                    format_ = SampleFormat::Float32;
                    period_ = period;
                    status.rates = {rate_};
                }
            }
        }
        CoTaskMemFree(mix);
        return opened;
    }

    // 排他: 機器を独り占めする。使える形式を、良い順に探す
    bool openExclusive(const AudioConfig& config, AudioStatus& status) {
        constexpr SampleFormat formats[] = {SampleFormat::Float32, SampleFormat::Int32, SampleFormat::Int24in32,
                                            SampleFormat::Int24, SampleFormat::Int16};
        const auto pick = [&](int rate) {
            for (const SampleFormat format : formats) {
                const WAVEFORMATEXTENSIBLE wave = stereo(rate, format);
                if (client_->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &wave.Format, nullptr) == S_OK) {
                    format_ = format;
                    return true;
                }
            }
            return false;
        };
        for (const int rate : {44100, 48000, 88200, 96000, 176400, 192000}) {
            if (pick(rate)) status.rates.push_back(rate);
        }
        if (status.rates.empty()) return false;
        const auto has = [&](int rate) { return std::find(status.rates.begin(), status.rates.end(), rate) != status.rates.end(); };
        rate_ = has(config.rate) ? config.rate : has(kDefaultRate) ? kDefaultRate : status.rates.front();
        pick(rate_);
        channels_ = 2;
        REFERENCE_TIME standard = 0, least = 0;
        client_->GetDevicePeriod(&standard, &least);
        const int smallest = static_cast<int>(std::ceil(static_cast<double>(least) * rate_ / kSecond));
        for (const int size : {128, 256, 512, 1024, 2048}) {
            if (size >= smallest) status.sizes.push_back(size);
        }
        const int frames = (std::max)(config.frames ? config.frames : 512, smallest);
        const WAVEFORMATEXTENSIBLE wave = stereo(rate_, format_);
        REFERENCE_TIME length = (std::max)(static_cast<REFERENCE_TIME>(std::llround(static_cast<double>(kSecond) * frames / rate_)), least);
        const auto initialize = [&] {
            return client_->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, length, length,
                                       &wave.Format, nullptr);
        };
        HRESULT result = initialize();
        if (result == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {  // 機器の区切りに合わせてやり直す
            UINT32 aligned = 0;
            client_->GetBufferSize(&aligned);
            length = static_cast<REFERENCE_TIME>(std::llround(static_cast<double>(kSecond) * aligned / rate_));
            if (!activate()) return false;
            result = initialize();
        }
        period_ = 0;
        return SUCCEEDED(result);
    }

    // 空いている分を書く。排他では、毎回バッファ全体を書く
    bool fill() {
        UINT32 padding = 0;
        if (!exclusive_ && FAILED(client_->GetCurrentPadding(&padding))) return false;
        const UINT32 frames = bufferFrames_ - padding;
        if (frames == 0) return true;
        BYTE* data = nullptr;
        if (FAILED(render_->GetBuffer(frames, &data))) return false;
        source_(scratch_.data(), static_cast<int>(frames));
        const int width = bytesOf(format_);
        if (channels_ > 2) std::memset(data, 0, static_cast<std::size_t>(frames) * channels_ * width);
        for (int side = 0; side < 2; ++side) {
            writeSamples(scratch_.data() + side, 2, data + side * width, channels_, static_cast<int>(frames), format_);
        }
        return SUCCEEDED(render_->ReleaseBuffer(frames, 0));
    }

    const bool exclusive_;
    Render source_;
    HANDLE event_ = nullptr;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioRenderClient> render_;
    std::vector<float> scratch_;
    std::unique_ptr<WasapiInput> input_;
    UINT32 bufferFrames_ = 0, period_ = 0;
    int rate_ = kDefaultRate, channels_ = 2;
    SampleFormat format_ = SampleFormat::Float32;
};

}  // namespace

std::unique_ptr<AudioOutput> makeWasapiOutput(bool exclusive) { return std::make_unique<WasapiOutput>(exclusive); }

std::vector<AudioPlace> wasapiDevices(bool capture) {
    std::vector<AudioPlace> out;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> list;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(capture ? eCapture : eRender, DEVICE_STATE_ACTIVE, &list))) {
        return out;
    }
    UINT count = 0;
    list->GetCount(&count);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        if (FAILED(list->Item(i, &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &properties))) continue;
        PROPVARIANT name;
        PropVariantInit(&name);
        if (SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR) {
            out.push_back({deviceId(device.Get()), utf8(name.pwszVal)});
        }
        PropVariantClear(&name);
    }
    return out;
}

}  // namespace dropa::platform
