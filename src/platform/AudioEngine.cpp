#include <string>
#include "AudioEngine.h"

#include <avrt.h>
#include <objbase.h>

#include <algorithm>
#include <cstring>

namespace dropa::platform {
namespace {
constexpr ULONGLONG kKeepOpen = 30000;  // ミリ秒。鳴らし終えた出力を開けておく長さ
}

bool AudioEngine::play(double from) {
    stop();
    pressed_ = GetTickCount64();
    soundAfter_ = -1;
    if (!ensureOutput()) return false;
    lendInstruments(true);
    player_.start(status_.rate, from);
    std::lock_guard<std::mutex> lock(mixMutex_);
    playing_ = true;
    return true;
}

void AudioEngine::stop() {
    bool wasPlaying = false;
    {
        std::lock_guard<std::mutex> lock(mixMutex_);  // ここを抜けたら、音声のスレッドは player_ に触らない
        wasPlaying = playing_.exchange(false);
    }
    if (wasPlaying) lendInstruments(false);
    {
        std::lock_guard<std::mutex> lock(lifeMutex_);
        keepUntil_ = GetTickCount64() + kKeepOpen;
    }
    // 待つのをやめても、作るのは裏で続ける(次に押した時にすぐ鳴るように)
    if (const std::string report = player_.stallReport(); wasPlaying && !report.empty()) log_.write("lookahead", report);
    const long long after = soundAfter_.exchange(-1);
    if (after >= 0 && player_.lookaheadMillis() > 0) {
        log_.write("lookahead", "sound after " + std::to_string(after) + " ms, build " +
                                    std::to_string(player_.lookaheadMillis()) + " ms");
    }
}

void AudioEngine::audition(const PlayNote& note, double seconds, Mix mix) {
    if (!ensureOutput()) return;
    // 再生中の差し込み音源は、再生している側で鳴らす(1つの音源を2か所で動かさない)
    if (playing_ && instruments_.count(note.track)) return player_.audition(note, seconds);
    startPreview();
    preview_.setMix(std::move(mix));
    preview_.audition(note, seconds);
}

void AudioEngine::startPreview() {
    if (previewOn_) return;
    preview_.metronome().setClickEnabled(false);
    preview_.start(status_.rate);
    std::lock_guard<std::mutex> lock(mixMutex_);
    previewOn_ = true;
}

void AudioEngine::setInstruments(const Instruments& instruments) {
    instruments_ = instruments;
    std::set<int> external;
    for (const auto& [id, instrument] : instruments_) external.insert(id);
    player_.setExternalTracks(std::move(external));  // 停止中の次の setNotes で、先読みから外れる
    lendInstruments(playing_);
}

void AudioEngine::setReaders(const Readers& readers) {
    // 支度は画面側のスレッドで済ませる。作っている最中に重なると、その分が無音になるので手を止める
    player_.cancelLookahead();
    for (const auto& [id, reader] : readers) reader.instrument->prepare(status_.rate > 0 ? status_.rate : 48000, kBlock);
    player_.setReaders(readers);
}

void AudioEngine::lendInstruments(bool toPlayer) {
    (toPlayer ? preview_ : player_).setInstruments({});
    (toPlayer ? player_ : preview_).setInstruments(instruments_);
}

void AudioEngine::setMonitoring(bool on) {
    monitor_ = on;
    if (on && ensureOutput()) startPreview();
}

AudioStatus AudioEngine::setAudio(const AudioConfig& config, bool probe) {
    stop();
    close();
    config_ = config;
    if (!probe) return {};  // 起動した時は覚えるだけ。鳴らすまで機器に触らない
    ensureOutput();
    return status_;
}

// 開かずに、機器の名前だけ集める(ドライバは読み込まない)
AudioStatus AudioEngine::audioDevices(const std::string& mode) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    AudioStatus status;
    status.outputs = mode == "asio" ? asioDrivers() : wasapiDevices(false);
    if (mode != "asio") status.inputs = wasapiDevices(true);
    if (com) CoUninitialize();
    return status;
}

void AudioEngine::openAudioPanel() {
    ensureOutput();
    panel_ = true;
}

bool AudioEngine::ensureOutput() {
    {
        std::lock_guard<std::mutex> lock(lifeMutex_);
        keepUntil_ = GetTickCount64() + kKeepOpen;
        if (alive_) return true;
    }
    if (thread_.joinable()) thread_.join();
    quit_ = false;
    std::promise<AudioStatus> started;
    std::future<AudioStatus> result = started.get_future();
    thread_ = std::thread([this, started = std::move(started)]() mutable { run(std::move(started)); });
    status_ = result.get();
    if (!status_.ok && thread_.joinable()) thread_.join();
    return status_.ok;
}

void AudioEngine::close() {
    quit_ = true;
    if (thread_.joinable()) thread_.join();
    quit_ = false;
}

std::unique_ptr<AudioOutput> AudioEngine::open(const AudioConfig& config, AudioStatus& status) {
    auto output = config.mode == "asio" ? makeAsioOutput() : makeWasapiOutput(config.mode == "exclusive");
    status.mode = config.mode;
    status.ok = output->open(config, [this](float* stereo, int frames) { render(stereo, frames); }, status);
    if (!status.ok) output.reset();
    return output;
}

void AudioEngine::run(std::promise<AudioStatus> started) {
    // ASIO のドライバは、STA のスレッドで窓のメッセージが配られることを期待する
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    DWORD taskIndex = 0;
    const HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);  // 音切れを防ぐ
    {
        AudioStatus status;
        status.outputs = config_.mode == "asio" ? asioDrivers() : wasapiDevices(false);
        if (config_.mode != "asio") status.inputs = wasapiDevices(true);
        std::unique_ptr<AudioOutput> output = open(config_, status);
        if (!output) log_.write("audio", "could not open the output: " + config_.mode);
        {
            std::lock_guard<std::mutex> lock(lifeMutex_);
            alive_ = output != nullptr;
        }
        const int rate = status.rate;
        started.set_value(status);
        while (output && !quit_) {
            if (panel_.exchange(false)) output->showPanel();
            if (!output->pump(100)) {
                // 出力先が抜けた・設定が変わった: 同じ速さでつなぎ直す(約3秒まで)
                AudioConfig again = config_;
                again.rate = rate;
                output.reset();
                for (int attempt = 0; attempt < 10 && !output && !quit_; ++attempt) {
                    Sleep(300);
                    AudioStatus next;
                    output = open(again, next);
                    if (output && next.rate != rate) output.reset();  // 速さが変わると、作った音がずれる
                }
                if (!output) log_.write("audio", "output lost and could not be reopened");
                continue;
            }
            std::lock_guard<std::mutex> lock(lifeMutex_);
            if (!playing_ && !monitor_ && GetTickCount64() >= keepUntil_) break;
        }
        panel_ = false;
        output.reset();  // COM の後始末より先に閉じる
        std::lock_guard<std::mutex> lock(mixMutex_);
        playing_ = false;
        previewOn_ = false;
    }
    {
        std::lock_guard<std::mutex> lock(lifeMutex_);
        alive_ = false;
    }
    if (task) AvRevertMmThreadCharacteristics(task);
    if (com) CoUninitialize();
}

void AudioEngine::render(float* stereo, int frames) {
    const std::size_t count = static_cast<std::size_t>(frames) * 2;
    std::memset(stereo, 0, count * sizeof(float));
    std::lock_guard<std::mutex> lock(mixMutex_);
    // 音を作る側が失敗しても、アプリは落とさずに無音を流して再生を終える
    try {
        if (playing_) {
            player_.render(stereo, frames, 2);
            if (soundAfter_ < 0 && player_.loading() < 0) soundAfter_ = static_cast<long long>(GetTickCount64() - pressed_);
        }
        if (previewOn_) {
            previewBuffer_.assign(count, 0.0f);
            preview_.render(previewBuffer_.data(), frames, 2);
            for (std::size_t i = 0; i < count; ++i) stereo[i] += previewBuffer_[i];
        }
    } catch (...) {
        std::memset(stereo, 0, count * sizeof(float));
        playing_ = false;
        previewOn_ = false;
    }
}

}  // namespace dropa::platform
