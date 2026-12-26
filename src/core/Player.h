#pragma once
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

#include "Bass808.h"
#include "Instrument.h"
#include "Metronome.h"
#include "Schedule.h"
#include "TruePeak.h"

namespace dropa {

// メーターに出す、前に読んでからの最大の大きさ
struct Levels {
    std::vector<std::array<float, 2>> channels;  // Mix の並び順。{左, 右}
    float left = 0.0f;
    float right = 0.0f;
    std::vector<std::array<float, 2>> channelsTrue;  // ランプ用の True Peak(1.0 を超えたら割れる)
    float leftTrue = 0.0f;
    float rightTrue = 0.0f;
    std::vector<std::pair<int, float>> wave;  // マスターの波形: {拍を kWavePerBeat で割った番号, 最大の大きさ}
};

constexpr int kWavePerBeat = 32;  // 画面側(wave.js)と合わせる

// トラックに差し込む音源。無いトラックは仮音源で鳴る
using Instruments = std::map<int, std::shared_ptr<IInstrument>>;

// 再生中の音を作る。メトロノームと仮音源を混ぜる。OS に依存しないのでそのままテストできる。
class Player {
public:
    Metronome& metronome() { return metronome_; }
    const Metronome& metronome() const { return metronome_; }

    void start(double sampleRate, double from = 0.0);
    void setNotes(std::vector<PlayNote> notes);  // 画面側のスレッドから。再生中でも差し替えられる
    void setMix(Mix mix);                        // 同上
    void setInstruments(const Instruments& instruments);  // 同上
    Levels takeLevels();                          // 画面側のスレッドから
    void audition(const PlayNote& note, double seconds);  // 試し聞き。曲の位置と関係なく、すぐに鳴らす
    void render(float* interleaved, int frames, int channels);

private:
    struct Voice {
        bool active = false;
        double phase = 0.0;  // 1周が1.0
        double step = 0.0;
        double end = 0.0;  // 鳴り終える拍
        double age = 0.0;  // 秒
        double level = 0.0;
        int track = 0;
        float left = 1.0f, right = 1.0f;          // いまの左右の音量
        float toLeft = 1.0f, toRight = 1.0f;      // 目標(急に変えるとノイズになるので、少しずつ近づける)
        int channel = -1;
        const Sample* sample = nullptr;  // サンプラーの音。本体は retained_ が持つ
        double cursor = 0.0;             // サンプルの読み出し位置
        int pitch = 0;
        bool stop = false;    // end で手で止める
        double fade = 0.0;    // 止めている途中なら、1サンプルで下げる量
        bool is808 = false;
        Bass808 bass{};
        double hold = 0.0;  // 0 より大きければ、拍ではなくこの秒数だけ押さえる(試し聞き)
    };
    static constexpr std::size_t kMeters = 64;
    static constexpr int kBlock = 256;           // 音源へは、この長さまでのまとまりで頼む
    static constexpr std::size_t kHeld = 64;     // 音源1つで同時に押さえられる音

    // 差し込んだ音源1つ分。音量と左右は、仮音源の音と同じ扱いにする
    struct Slot {
        std::shared_ptr<IInstrument> instrument;
        Voice strip;
        std::array<NoteEvent, kHeld * 4> events{};
        std::size_t eventCount = 0;
        std::array<std::pair<double, int>, kHeld> held{};  // {離す拍, 高さ}
        std::size_t heldCount = 0;
        std::array<float, kBlock> left{}, right{};

        void push(int offset, int pitch, bool on) {
            if (eventCount < events.size()) events[eventCount++] = {offset, pitch, on};
        }
    };

    void takePending();
    void seekNotes(double position);
    Voice* startVoice(const PlayNote& note, int offset);  // 音源に頼んだ時は nullptr
    bool startOnInstrument(const PlayNote& note, int offset);
    void releaseDue(double position, int offset);
    void playInstruments(int frames, float* left, float* right);
    void synthSample(double position, float& left, float& right);
    bool sampleSample(Voice& voice, double position, float& left, float& right);  // false で鳴り終わり
    void choke(const PlayNote& note);
    void mixVoice(Voice& voice, float sample_left, float sample_right, float& left, float& right);
    void aim(Voice& voice) const;
    void record(double position, float peak);
    void meterChannels(int frames);

    Metronome metronome_;
    std::array<Voice, 64> voices_{};
    std::vector<PlayNote> notes_;  // 音声スレッドが使う
    std::size_t next_ = 0;
    double sampleRate_ = 48000.0;

    std::mutex mutex_;
    std::vector<PlayNote> pending_;
    std::set<SamplePtr> retained_;  // 鳴っているかもしれない音を、音声スレッドで解放しないように持っておく
    bool changed_ = false;
    static constexpr std::size_t kAuditions = 32;
    std::vector<std::pair<PlayNote, double>> pendingAuditions_, auditions_;  // {音, 押さえる秒数}
    std::vector<std::unique_ptr<Slot>> slots_;         // 音声スレッドが使う
    std::vector<std::unique_ptr<Slot>> pendingSlots_;  // 差し替え待ち。古い方は次の setInstruments で解放する
    bool slotsChanged_ = false;
    Mix pendingMix_;
    bool mixChanged_ = false;
    Mix mix_;  // 音声スレッドが使う
    std::size_t channelCount_ = 0;  // 画面側が使う(メーターの数)
    float master_ = 1.0f;

    std::array<std::atomic<float>, kMeters * 2> peaks_{};  // [トラック * 2 + 左右]
    std::array<std::atomic<float>, 2> output_{};
    std::array<std::atomic<float>, kMeters * 2> truePeaks_{};
    std::array<std::atomic<float>, 2> outputTrue_{};

    // メーターは、同じトラックの音を全部足してから測る。[トラック][左右][まとまりの中の位置]
    std::vector<float> bus_ = std::vector<float>(kMeters * 2 * kBlock, 0.0f);
    std::array<TruePeak, kMeters * 2> channelTrue_{};
    std::array<TruePeak, 2> masterTrue_{};
    int offset_ = 0;  // いま混ぜている、まとまりの中の位置

    // 波形の受け渡し。書くのは音声スレッド、読むのは画面側だけなので、待たずに済むリングにする
    static constexpr std::size_t kWaveRing = 1024;
    std::array<std::pair<int, float>, kWaveRing> wave_{};
    std::atomic<std::size_t> waveWritten_{0}, waveRead_{0};
    int waveBin_ = -1;
    float wavePeak_ = 0.0f;
};

}  // namespace dropa
