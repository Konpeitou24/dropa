// ASIO の出力。インターフェースの定義は Steinberg の ASIO SDK(GPL-3.0)を使う
#include "AudioOutput.h"

#include <objbase.h>

#include <algorithm>
#include <atomic>

#include "../core/SampleFormat.h"
#include "asiosys.h"
#include "asio.h"
#include "iasiodrv.h"

namespace dropa::platform {
namespace {

constexpr wchar_t kDriversKey[] = L"SOFTWARE\\ASIO";

// ドライバの CLSID。name が無ければ最初のもの
bool findDriver(const std::string& name, CLSID& id, std::string& found) {
    for (const AudioPlace& driver : asioDrivers()) {
        if (!name.empty() && driver.id != name) continue;
        wchar_t text[64]{};
        DWORD size = sizeof(text);
        const std::wstring key = std::wstring(kDriversKey) + L"\\" + wide(driver.id);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"CLSID", RRF_RT_REG_SZ, nullptr, text, &size) != ERROR_SUCCESS) continue;
        if (FAILED(CLSIDFromString(text, &id))) continue;
        found = driver.id;
        return true;
    }
    return false;
}

bool formatOf(ASIOSampleType type, SampleFormat& format) {
    switch (type) {
        case ASIOSTInt16LSB: format = SampleFormat::Int16; return true;
        case ASIOSTInt24LSB: format = SampleFormat::Int24; return true;
        case ASIOSTInt32LSB: format = SampleFormat::Int32; return true;
        case ASIOSTFloat32LSB: format = SampleFormat::Float32; return true;
        case ASIOSTFloat64LSB: format = SampleFormat::Float64; return true;
        case ASIOSTInt32LSB16: format = SampleFormat::Int32Low16; return true;
        case ASIOSTInt32LSB18: format = SampleFormat::Int32Low18; return true;
        case ASIOSTInt32LSB20: format = SampleFormat::Int32Low20; return true;
        case ASIOSTInt32LSB24: format = SampleFormat::Int32Low24; return true;
        default: return false;
    }
}

class AsioOutput;
// ASIO の呼び返しには相手を渡せないので、開いている1つを覚えておく
std::atomic<AsioOutput*> active{nullptr};

class AsioOutput : public AudioOutput {
public:
    ~AsioOutput() override {
        if (driver_) {
            if (running_) driver_->stop();
            if (buffered_) driver_->disposeBuffers();
            driver_->Release();
        }
        AsioOutput* self = this;
        active.compare_exchange_strong(self, nullptr);
    }

    bool open(const AudioConfig& config, Render render, AudioStatus& status) override {
        source_ = std::move(render);
        CLSID id{};
        if (!findDriver(config.device, id, status.device)) return false;
        // ASIO は CLSID をインターフェースの番号にも使う決まり
        if (FAILED(CoCreateInstance(id, nullptr, CLSCTX_INPROC_SERVER, id, reinterpret_cast<void**>(&driver_)))) return false;
        if (!driver_->init(GetDesktopWindow())) return false;
        long inputs = 0, outputs = 0;
        if (driver_->getChannels(&inputs, &outputs) != ASE_OK || outputs < 1) return false;
        for (const int rate : {44100, 48000, 88200, 96000, 176400, 192000}) {
            if (driver_->canSampleRate(rate) == ASE_OK) status.rates.push_back(rate);
        }
        if (config.rate && driver_->canSampleRate(config.rate) == ASE_OK) driver_->setSampleRate(config.rate);
        ASIOSampleRate rate = 0;
        if (driver_->getSampleRate(&rate) != ASE_OK || rate <= 0) {
            rate = 48000;
            if (driver_->setSampleRate(rate) != ASE_OK) return false;
        }
        const long frames = chooseSize(config.frames, status.sizes);
        if (frames <= 0) return false;
        for (long i = 0; i < inputs; ++i) {
            ASIOChannelInfo info{};
            info.channel = i;
            info.isInput = ASIOTrue;
            if (driver_->getChannelInfo(&info) == ASE_OK) status.inputs.push_back({std::to_string(i), info.name});
        }

        channels_ = static_cast<int>((std::min)(outputs, 2L));
        for (int i = 0; i < channels_; ++i) {
            buffers_[i].isInput = ASIOFalse;
            buffers_[i].channelNum = i;
        }
        active = this;
        static ASIOCallbacks callbacks{&AsioOutput::onSwitch, &AsioOutput::onRate, &AsioOutput::onMessage, &AsioOutput::onTime};
        // 録音の入力は、選んだ1チャンネルを最初から用意しておく。用意できないドライバは出力だけにする
        const long input = config.input.empty() ? 0 : std::atol(config.input.c_str());
        if (inputs > 0) {
            buffers_[channels_].isInput = ASIOTrue;
            buffers_[channels_].channelNum = input >= 0 && input < inputs ? input : 0;
            hasInput_ = driver_->createBuffers(buffers_, channels_ + 1, frames, &callbacks) == ASE_OK;
        }
        if (!hasInput_ && driver_->createBuffers(buffers_, channels_, frames, &callbacks) != ASE_OK) return false;
        buffered_ = true;
        if (hasInput_) {
            ASIOChannelInfo info{};
            info.channel = buffers_[channels_].channelNum;
            info.isInput = ASIOTrue;
            hasInput_ = driver_->getChannelInfo(&info) == ASE_OK && formatOf(info.type, inputFormat_);
        }
        for (int i = 0; i < channels_; ++i) {
            ASIOChannelInfo info{};
            info.channel = i;
            info.isInput = ASIOFalse;
            if (driver_->getChannelInfo(&info) != ASE_OK || !formatOf(info.type, formats_[i])) return false;
        }
        frames_ = static_cast<int>(frames);
        scratch_.assign(static_cast<std::size_t>(frames_) * 2, 0.0f);
        outputReady_ = driver_->outputReady() == ASE_OK;
        long inputLatency = 0, outputLatency = 0;
        driver_->getLatencies(&inputLatency, &outputLatency);
        status.rate = static_cast<int>(rate);
        status.frames = frames_;
        status.latencyMs = (outputLatency > 0 ? outputLatency : frames_) * 1000.0 / rate;
        status.inputLatencyMs = inputs > 0 ? inputLatency * 1000.0 / rate : 0.0;
        inputLatencyMs_ = status.inputLatencyMs;
        heard_.reserve(static_cast<std::size_t>(frames_) * 4);
        running_ = driver_->start() == ASE_OK;
        return running_;
    }

    // 音は ASIO のスレッドが取りに来る。ここではメッセージを配るだけ
    bool pump(DWORD milliseconds) override {
        waitAndDispatch(nullptr, milliseconds);
        return !reset_;
    }

    void showPanel() override {
        if (driver_) driver_->controlPanel();
    }

    int openInput(const AudioConfig&, double& latencyMs) override {
        latencyMs = inputLatencyMs_;
        capturing_ = hasInput_;
        return hasInput_ ? 1 : 0;
    }
    void closeInput() override { capturing_ = false; }
    void readInput(std::vector<float>& into) override {  // ASIO のスレッドから(play の中)
        into.insert(into.end(), heard_.begin(), heard_.end());
        heard_.clear();
    }

private:
    // 選べる大きさの一覧を作り、使うものを返す
    long chooseSize(int wanted, std::vector<int>& sizes) {
        long least = 0, most = 0, preferred = 0, step = 0;
        if (driver_->getBufferSize(&least, &most, &preferred, &step) != ASE_OK) return 0;
        if (step == -1) {  // 2 の累乗だけ
            for (long size = least; size > 0 && size <= most; size *= 2) sizes.push_back(size);
        } else if (step > 0) {
            for (long size = 32; size <= most; size *= 2) {
                if (size >= least && (size - least) % step == 0) sizes.push_back(size);
            }
        }
        if (std::find(sizes.begin(), sizes.end(), preferred) == sizes.end()) sizes.push_back(preferred);
        std::sort(sizes.begin(), sizes.end());
        return std::find(sizes.begin(), sizes.end(), wanted) != sizes.end() ? wanted : preferred;
    }

    void play(long index) {
        if (capturing_) {
            const std::size_t at = heard_.size() < static_cast<std::size_t>(frames_) * 3 ? heard_.size() : 0;
            heard_.resize(at + frames_);
            readSamples(buffers_[channels_].buffers[index], frames_, inputFormat_, heard_.data() + at);
        }
        source_(scratch_.data(), frames_);
        if (channels_ == 1) {  // 出力が1本だけなら、左右を混ぜて出す
            for (int i = 0; i < frames_; ++i) scratch_[i * 2] = (scratch_[i * 2] + scratch_[i * 2 + 1]) * 0.5f;
        }
        for (int i = 0; i < channels_; ++i) {
            writeSamples(scratch_.data() + i, 2, buffers_[i].buffers[index], 1, frames_, formats_[i]);
        }
        if (outputReady_) driver_->outputReady();
    }

    static void onSwitch(long index, ASIOBool) {
        if (AsioOutput* self = active) self->play(index);
    }
    static ASIOTime* onTime(ASIOTime*, long index, ASIOBool direct) {
        onSwitch(index, direct);
        return nullptr;
    }
    static void onRate(ASIOSampleRate) {
        if (AsioOutput* self = active) self->reset_ = true;
    }
    static long onMessage(long selector, long value, void*, double*) {
        switch (selector) {
            case kAsioSelectorSupported:
                return value == kAsioEngineVersion || value == kAsioResetRequest || value == kAsioLatenciesChanged;
            case kAsioEngineVersion: return 2;
            case kAsioResetRequest:  // 設定画面でバッファを変えた時など。開き直す
                if (AsioOutput* self = active) self->reset_ = true;
                return 1;
            case kAsioLatenciesChanged: return 1;
            default: return 0;
        }
    }

    IASIO* driver_ = nullptr;
    Render source_;
    ASIOBufferInfo buffers_[3]{};  // 出力2つと、録音の入力1つ
    SampleFormat formats_[2]{}, inputFormat_{};
    std::vector<float> heard_;  // 取り込んで、まだ渡していない入力
    std::atomic<bool> capturing_{false};
    double inputLatencyMs_ = 0.0;
    bool hasInput_ = false;
    std::vector<float> scratch_;
    std::atomic<bool> reset_{false};
    int channels_ = 0, frames_ = 0;
    bool buffered_ = false, running_ = false, outputReady_ = false;
};

}  // namespace

std::unique_ptr<AudioOutput> makeAsioOutput() { return std::make_unique<AsioOutput>(); }

std::vector<AudioPlace> asioDrivers() {
    std::vector<AudioPlace> out;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kDriversKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return out;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256]{};
        DWORD length = 256;
        if (RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        out.push_back({utf8(name), utf8(name)});
    }
    RegCloseKey(key);
    return out;
}

}  // namespace dropa::platform
