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
    openedAfter_ = static_cast<long long>(GetTickCount64() - pressed_);
    lendInstruments(true);
    player_.start(status_.rate, from);
    std::lock_guard<std::mutex> lock(mixMutex_);
    playing_ = true;
    return true;
}

bool AudioEngine::startRecording() {
    if (!playing_) return false;
    inputChannels_ = -1;
    inputRequest_ = 1;
    for (int waited = 0; inputChannels_ < 0 && waited < 3000; waited += 5) Sleep(5);
    const int channels = inputChannels_;
    if (channels <= 0) {
        inputRequest_ = 2;
        return false;
    }
    const long long latency = static_cast<long long>((status_.latencyMs + inputLatencyMs_) * status_.rate / 1000.0);
    std::lock_guard<std::mutex> lock(mixMutex_);
    recorder_.begin(status_.rate, channels, latency);
    capturing_ = true;
    return true;
}

Take AudioEngine::stopRecording() {
    Take take;
    {
        std::lock_guard<std::mutex> lock(mixMutex_);
        if (capturing_) take = recorder_.finish();
        capturing_ = false;
    }
    inputRequest_ = 2;
    return take;
}

Progress AudioEngine::recordingProgress() {
    std::lock_guard<std::mutex> lock(mixMutex_);
    return capturing_ ? recorder_.progress() : Progress{};
}

void AudioEngine::serveInput(AudioOutput& output, int rate) {
    const int request = inputRequest_.exchange(0);
    if (!request) return;
    {
        std::lock_guard<std::mutex> lock(mixMutex_);  // ここを抜けたら、音声のスレッドは入力を読まない
        input_ = nullptr;
    }
    output.closeInput();
    if (request != 1) {
        inputChannels_ = 0;
        return;
    }
    AudioConfig config = config_;
    config.rate = rate;
    double latency = 0.0;
    const int channels = output.openInput(config, latency);
    if (channels > 0) {
        std::lock_guard<std::mutex> lock(mixMutex_);
        input_ = &output;
    } else {
        log_.write("audio", "could not open the input");
    }
    inputLatencyMs_ = latency;
    inputChannels_ = channels;
}

void AudioEngine::stop() {
    bool wasPlaying = false;
    {
        std::lock_guard<std::mutex> lock(mixMutex_);  // ここを抜けたら、音声のスレッドは player_ に触らない
        wasPlaying = playing_.exchange(false);
    }
    if (wasPlaying) {
        player_.releaseInstruments();  // 押さえたままの鍵を残すと、鳴り続ける
        lendInstruments(false);
    }
    {
        std::lock_guard<std::mutex> lock(lifeMutex_);
        keepUntil_ = GetTickCount64() + kKeepOpen;
    }
    // 待つのをやめても、作るのは裏で続ける(次に押した時にすぐ鳴るように)
    if (const std::string report = player_.stallReport(); wasPlaying && !report.empty()) log_.write("lookahead", report);
    const long long after = soundAfter_.exchange(-1);
    if (after >= 0 && player_.lookaheadMillis() > 0) {
        // どこで待ったかも残す(機器を開くのにかかった時間と、先読みを待ったトラック)
        log_.write("lookahead", "sound after " + std::to_string(after) + " ms (device " + std::to_string(openedAfter_) +
                                    " ms, waited for track " + std::to_string(player_.startTrack()) + "), build " +
                                    std::to_string(player_.lookaheadMillis()) + " ms");
    }
}

void AudioEngine::unload() {
    stop();
    {
        std::lock_guard<std::mutex> lock(mixMutex_);  // ここを抜けたら、音声のスレッドは preview_ に触らない
        previewOn_ = false;
    }
    player_.unload();
    preview_.unload();
}

void AudioEngine::silence() {
    stop();
    {
        std::lock_guard<std::mutex> lock(mixMutex_);  // ここを抜けたら、音声のスレッドは preview_ に触らない
        previewOn_ = false;
    }
    player_.dropAuditions();
    preview_.dropAuditions();
    // reset は、押さえたままの鍵を離してから音源を入れ直す。エフェクトは prepare で余韻が消える
    for (const auto& [id, instrument] : instruments_) instrument->reset();
    for (const auto& [id, effect] : effects_) effect->prepare(rate());
    if (monitor_) startPreview();  // 音源の画面を開いている間は、動かし続ける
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

void AudioEngine::setEffectPlugins(const EffectPlugins& plugins) {
    effects_ = plugins;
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
    (toPlayer ? preview_ : player_).setEffectPlugins({});  // 1つの VST3 を2か所で動かさない
    (toPlayer ? player_ : preview_).setEffectPlugins(effects_);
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
            serveInput(*output, rate);
            if (!output->pump(100)) {
                // 出力先が抜けた・設定が変わった: 同じ速さでつなぎ直す(約3秒まで)
                AudioConfig again = config_;
                again.rate = rate;
                {
                    std::lock_guard<std::mutex> lock(mixMutex_);
                    input_ = nullptr;  // 入力は出力と一緒に閉じる。録音はここまで
                }
                inputChannels_ = 0;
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
        {
            std::lock_guard<std::mutex> lock(mixMutex_);
            input_ = nullptr;
        }
        inputChannels_ = 0;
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
            const double position = player_.metronome().position();
            const double counting = player_.countRemaining();
            // 数えの4拍目から取り込む(早めに入った音の頭を欠かさない)。曲の頭より前は置き場が無い
            const double at = position - counting;
            const bool early = counting <= 1.0 && at >= 0.0;
            player_.render(stereo, frames, 2);
            if (capturing_ && input_) {
                heard_.clear();
                input_->readInput(heard_);
                recorder_.feed(heard_.data(), heard_.size(), player_.loading() < 0 && early, at);
            }
            if (soundAfter_ < 0 && player_.loading() < 0) soundAfter_ = static_cast<long long>(GetTickCount64() - pressed_);
        }
        if (previewOn_) {
            previewBuffer_.assign(count, 0.0f);
            preview_.render(previewBuffer_.data(), frames, 2);
            for (std::size_t i = 0; i < count; ++i) stereo[i] += previewBuffer_[i];
        }
    } catch (const std::exception& e) {
        // 音声スレッドではログを書かず、文だけ置いて画面側に任せる
        if (!failed_.load(std::memory_order_acquire)) {
            std::strncpy(failure_.data(), e.what(), failure_.size() - 1);
            failed_.store(true, std::memory_order_release);
        }
        std::memset(stereo, 0, count * sizeof(float));
        playing_ = false;
        previewOn_ = false;
    } catch (...) {
        if (!failed_.load(std::memory_order_acquire)) {
            std::strncpy(failure_.data(), "unknown exception", failure_.size() - 1);
            failed_.store(true, std::memory_order_release);
        }
        std::memset(stereo, 0, count * sizeof(float));
        playing_ = false;
        previewOn_ = false;
    }
}

}  // namespace dropa::platform
