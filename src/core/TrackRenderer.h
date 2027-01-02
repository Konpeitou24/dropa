#pragma once
#include <array>
#include <memory>
#include <utility>
#include <vector>

#include "Bass808.h"
#include "GuitarString.h"
#include "Instrument.h"
#include "Schedule.h"

namespace dropa {

constexpr int kBlock = 256;  // 一度に作る長さの上限

// トラック1本分の音を作る。音量と左右は掛けない(掛けるのは Player)。
// ほかのトラックと何も共有しないので、トラックごとに別々に作れる
class TrackRenderer {
public:
    explicit TrackRenderer(int track) : track_(track) {}
    int track() const { return track_; }

    // どれも、音を作るスレッドから(止まっている間は画面側からでもよい)。確保も解放もしない
    void start(double sampleRate);  // 鳴っている音を捨てて、最初の状態にする
    void swapNotes(std::vector<PlayNote>& notes) { notes_.swap(notes); }  // このトラックの音。始まる順
    void swapInstrument(std::shared_ptr<IInstrument>& instrument);       // 空なら内蔵の音で鳴る
    void release();  // 差し込み音源に押さえさせている鍵とペダルを、全部離す。音源を手放す前に
    void seek(double position);  // position より前に始まる音は、鳴らし直さない
    void audition(const PlayNote& note, double seconds);
    void wrap(double length, double from);  // 繰り返しで length 拍戻って from へ。鳴っている音は残りの長さを保つ

    // positions[i] は i サンプル目の曲の位置(拍)。left と right へは上書きする。frames は kBlock まで
    void render(const double* positions, int frames, float* left, float* right) noexcept;
    bool sounding() const;  // まだ鳴る音があるか(差し込み音源は常に true)

    const std::vector<PlayNote>& notes() const { return notes_; }
    IInstrument* instrument() const { return instrument_.get(); }

private:
    struct Voice {
        bool active = false;
        double phase = 0.0;  // 1周が1.0
        double step = 0.0;
        double end = 0.0;  // 鳴り終える拍
        double age = 0.0;  // 秒
        double level = 0.0;
        float gain = 1.0f;                // 打鍵の強さ
        const Sample* sample = nullptr;  // サンプラーの音。本体は Player が持つ
        double cursor = 0.0;             // サンプルの読み出し位置
        int pitch = 0;
        bool stop = false;  // end で手で止める
        bool clip = false;  // 録音した音
        double fade = 0.0;  // 止めている途中なら、1サンプルで下げる量
        bool is808 = false;
        Bass808 bass{};
        bool isGuitar = false;
        int string = 0;
        GuitarString guitar{};
        double hold = 0.0;  // 0 より大きければ、拍ではなくこの秒数だけ押さえる(試し聞き)
    };
    static constexpr std::size_t kHeld = 64;  // 差し込み音源で同時に押さえられる音

    struct Audition {  // 差し込み音源の試し聞き: 残りのサンプル数で離す
        long left = 0;
        int pitch = 0;
    };
    std::array<Audition, 8> auditions_{};
    void releaseAuditions(int offset);

    Voice* startVoice(const PlayNote& note, int offset);  // 差し込み音源に頼んだ時は nullptr
    void press(const PlayNote& note, int offset);         // 差し込み音源へ
    void releaseDue(double position, int offset);
    void push(const NoteEvent& event) {
        if (eventCount_ < events_.size()) events_[eventCount_++] = event;
    }
    void voiceSample(double position, float& left, float& right);
    bool sampleSample(Voice& voice, double position, float& left, float& right);  // false で鳴り終わり
    void choke(const PlayNote& note);
    void playInstrument(int frames, float* left, float* right) noexcept;

    int track_;
    double sampleRate_ = 48000.0;
    std::vector<PlayNote> notes_;
    std::size_t next_ = 0;
    bool resume_ = false;  // 途中まで進んだ録音を、次に作る所から鳴らし直す
    void resumeClips(double position);
    std::array<Voice, 64> voices_{};  // 同時に鳴らせる音は、トラックごとに 64
    bool voicing_ = false;            // 鳴っている声があるか(無いトラックは調べずに済ませる)

    std::shared_ptr<IInstrument> instrument_;
    std::array<NoteEvent, kHeld * 4> events_{};
    std::size_t eventCount_ = 0;
    std::array<std::pair<double, int>, kHeld> held_{};  // {離す拍, 高さ}
    std::size_t heldCount_ = 0;
    double pedalUntil_ = 0.0;  // ペダルを離す拍
    bool pedalDown_ = false;
};

}  // namespace dropa
