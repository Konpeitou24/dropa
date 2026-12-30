#include "WasapiInput.h"

#include <mmdeviceapi.h>
#include <mmreg.h>

#include "AudioOutput.h"

using Microsoft::WRL::ComPtr;

namespace dropa::platform {

bool WasapiInput::open(const std::string& id, int rate, double& latencyMs) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) return false;
    DWORD state = 0;
    if (id.empty() || FAILED(devices->GetDevice(wide(id).c_str(), &device)) || FAILED(device->GetState(&state)) ||
        state != DEVICE_STATE_ACTIVE) {
        device.Reset();
        if (FAILED(devices->GetDefaultAudioEndpoint(eCapture, eConsole, &device))) return false;
    }
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client_.GetAddressOf())))) {
        return false;
    }
    WAVEFORMATEX wave{WAVE_FORMAT_IEEE_FLOAT, 2, static_cast<DWORD>(rate), static_cast<DWORD>(rate * 8), 8, 32, 0};
    constexpr REFERENCE_TIME kSecond = 10000000;  // 溜めておける長さ。取りこぼさないように長め
    if (FAILED(client_->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                   AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, kSecond, 0,
                                   &wave, nullptr)) ||
        FAILED(client_->GetService(IID_PPV_ARGS(&capture_)))) {
        return false;
    }
    REFERENCE_TIME latency = 0, period = 0;
    client_->GetStreamLatency(&latency);
    client_->GetDevicePeriod(&period, nullptr);
    latencyMs = (latency + period) / 10000.0;
    return SUCCEEDED(client_->Start());
}

void WasapiInput::read(std::vector<float>& into) {
    UINT32 next = 0;
    while (capture_ && SUCCEEDED(capture_->GetNextPacketSize(&next)) && next > 0) {
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        if (FAILED(capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) return;
        const float* values = reinterpret_cast<const float*>(data);
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) into.insert(into.end(), std::size_t{frames} * 2, 0.0f);
        else into.insert(into.end(), values, values + std::size_t{frames} * 2);
        capture_->ReleaseBuffer(frames);
    }
}

}  // namespace dropa::platform
