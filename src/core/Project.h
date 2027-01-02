#pragma once
#include "Automation.h"
#include "Effect.h"
#include "PluginRef.h"
#include "Bass808.h"
#include <array>
#include <map>
#include <optional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Pitch.h"
#include "Sample.h"

namespace dropa {

constexpr int kDefaultVelocity = 100;

// MIDI のノート。start と length は拍。start は曲の先頭から数える
struct Note {
    int pitch;  // MIDI ノート番号(60 = C4)
    double start;
    double length;
    // ノートの印。意味はトラックの種類で決まる
    //   仮音源: 和音の予想 0=自動 / 1=外す / 2=入れる
    //   ドラム: 1=右端で手で止める(シンバル)
    int chord = 0;
    int velocity = kDefaultVelocity;  // 打つ強さ 1〜127
    int technique = 0;                // ギターの奏法。下2ビット: 1=半音 2=全音 3=戻し、+4=ビブラート
};

constexpr double kMaxGain = 2.0;  // 約 +6dB

// ミキサーの1列分。column と row は画面に置いたマス(-1 はまだ置いていない = 自動で並べる)
struct ChannelStrip {
    double volume = 1.0;  // 倍率
    double pan = 0.0;     // -1(左) 〜 1(右)
    bool mute = false;
    bool solo = false;
    int column = -1;
    int row = -1;
};


// パッドのつまみ: LEVEL, PITCH, ATTACK, DECAY, RELEASE, SEND(0〜1)
using PadKnobs = std::array<double, 8>;
constexpr PadKnobs kFlatKnobs{0.5, 0.5, 0.0, 1.0, 1.0, 0.0, 0.0, 0.5};
// パッドごとの音量(倍率 0〜2)と左右(-1〜1)
struct PadMix {
    double volume = 1.0;
    double pan = 0.0;
    bool operator==(const PadMix& other) const { return volume == other.volume && pan == other.pan; }
};
// SEND で送った音を響かせる共鳴器: DECAY, BODY, TUNE(0〜1)
using Resonator = std::array<double, 3>;
constexpr Resonator kFlatResonator{0.5, 0.5, 0.5};

// 差し込みの音源(VST3)。state は音源が保存した中身(取り消しの履歴と共有する)
// 録音した音を置いた場所。長さは音そのもの(拍にすると、テンポで変わる)
struct Clip {
    double start;  // 拍
    SamplePtr sample;           // 鳴らす音
    SamplePtr source;           // 音程を直す前の音。直していなければ空
    std::vector<Tune> tunes;    // 直し方
};
// 元の録音から、直した音を作り直す。直す所が無ければ元に戻る
void applyTunes(Clip& clip, std::vector<Tune> tunes);
inline double clipBeats(const Clip& clip, double bpm) {
    const double channels = clip.sample->channels == 2 ? 2.0 : 1.0;
    return clip.sample->data.size() / channels / clip.sample->rate * bpm / 60.0;
}

struct Track {
    int id;
    std::string name;  // UTF-8。空なら画面側が既定の名前を出す
    std::vector<Note> notes{};
    ChannelStrip strip{};
    bool drum = false;                // ドラムサンプラーか
    bool bass808 = false;             // 808ベースか(ドラムでない時。どちらでもなければ仮音源)
    Bass808Knobs knobs808 = kBass808Knobs;
    bool guitar = false;              // 内蔵のエレキギターか
    std::array<double, 2> knobsGuitar{0.5, 0.5};  // 走り・もたり、ストラムの速さ(0〜1)
    std::map<int, SamplePtr> pads{};  // 音の高さ → 読み込んだ音。無い段は内蔵の音
    std::map<int, std::string> padNames{};  // 段に付けた名前
    std::map<int, PadKnobs> padKnobs{};     // つまみを回したパッドだけ
    std::map<int, PadMix> padMix{};         // 音量か左右を変えたパッドだけ
    Resonator resonator = kFlatResonator;
    double swing = 0.0;  // 裏の 16 分を後ろへずらす量 0〜1(ドラムだけ)
    std::vector<int> rows{};          // ドラムで並べる楽器(音の高さ)。空なら画面の基本の並び
    int number = 0;                   // 既定の名前の番号(種類ごと)。名前を付けたトラックは 0
    std::optional<PluginRef> plugin{};  // 差し込み音源(ドラムでも 808 でもない時だけ)
    bool audio = false;         // 録音した音を置くトラックか。音源を選ぶと、ノートのトラックに戻る
    std::vector<Clip> clips{};  // 始まる順。重ならない
    std::vector<Effect> inserts{};  // 音量の前に、上から順にかける
    std::map<int, double> sends{};  // {送り先の ID, 量 0〜1}。音量と左右の後から分ける
    bool automation = false;          // 音は持たず、出力先にしたトラックの音量を動かすトラックか
    std::vector<AutoPoint> points{};  // オートメーションの点(拍の順)
    int output = 0;                   // 出力先。0 はマスター、それ以外はオートメーショントラックの ID
};

// 移調の切り替わり。beat(小節の頭)から次の切り替わりまで、打ち込んだ音を semitones 半音ずらして鳴らす
struct Transpose {
    double beat;
    int semitones;
};
constexpr int kMaxTranspose = 11;

constexpr double kMinBpm = 20.0;
constexpr double kMaxBpm = 999.0;

// Model: 曲の中身だけを持ち、画面やファイルを知らない。
class Project {
public:
    std::string name;
    double bpm = 120.0;
    double master = 1.0;  // 全体の音量(倍率)
    std::vector<Effect> inserts;  // 全体にかけるエフェクト

    std::vector<SendBus> sends;  // 送り先
    int addSend();  // 付けた ID、足せなければ 0
    bool removeSend(int id);
    bool setSendLevel(int id, double level);
    bool setSend(int track, int id, double amount);
    void restoreSend(SendBus bus);  // 読み込み用

    // target はトラックの ID(0 は全体、負は送り先)。addEffect は付けた ID、差せなければ 0
    int addPluginEffect(int target, PluginRef plugin);  // VST3 を差す
    bool setEffectState(int effect, const std::string& component, const std::string& controller);
    bool removeEffect(int target, int effect);
    bool moveEffect(int target, int effect, int to);
    bool setEffect(int target, int effect, bool on);
    void restoreInserts(int target, std::vector<Effect> effects);  // 読み込み用

    // 並びは拍の順。小節の頭に丸め、前と同じ値の切り替わりは捨てる。変わらなければ false
    bool setTransposes(std::vector<Transpose> list);
    const std::vector<Transpose>& transposes() const { return transposes_; }
    int transposeAt(double beat) const;

    void setBpm(double value);
    const Track& addInstrumentTrack();
    const Track& addAudioTrack();
    // オートメーション: トラックをそれに切り替え、他のトラックの出力先にして使う
    bool setAutomation(int id);
    bool setPoints(int id, std::vector<AutoPoint> points);
    bool setOutput(int id, int target);  // target は 0(マスター)かオートメーショントラック
    const std::vector<AutoPoint>* pointsFor(const Track& track) const;  // 出力先の点。マスターなら nullptr
    // 録音のトラックに切り替える。ノートと録音は、切り替えても残しておく(使わない方は鳴らない)
    bool setAudioTrack(int id);
    // 録音した音を置く。重なる前の音は、重なる分だけ削る(左右に残れば2つに分かれる)
    bool addClip(int id, Clip clip);
    bool moveClip(int id, std::size_t index, double start);  // 重なっていてもそのまま動かす
    // 録音の範囲の編集(拍)。空ける / 写す(始まりは範囲の頭から) / 写したものを置く
    bool eraseRange(int id, double from, double to);
    std::vector<Clip> copyRange(int id, double from, double to) const;
    bool pasteClips(int id, double at, double span, const std::vector<Clip>& clips);
    bool tuneClip(int id, int index, std::vector<Tune> tunes);
    bool removeTrack(int id);
    bool moveTrack(int id, int to);  // 一覧の to 番目(0始まり)へ。範囲外は端に丸める
    bool setDrum(int id, bool drum);
    bool setBass808(int id, bool bass808);  // 音程のある音源を選ぶ(ドラムはやめる)
    bool setPlugin(int id, PluginRef plugin);  // 音程のある音源を差し込み音源にする
    // 音源の状態を覚え直す(取り消しの対象ではない)。変わらなければ false
    bool setPluginState(int id, const std::string& component, const std::string& controller);
    bool setKnob808(int id, int knob, double value);
    bool setGuitar(int id);  // 内蔵のエレキギターにする
    bool setGuitarKnob(int id, int knob, double value);
    bool setSample(int id, int pitch, SamplePtr sample);  // nullptr で内蔵の音に戻す
    bool setPadMix(int id, int pitch, PadMix mix);  // そのままの値に戻すと消える
    bool setPadKnobs(int id, int pitch, PadKnobs knobs);  // そのままの値に戻すと消える
    bool setResonator(int id, Resonator values);
    bool setSwing(int id, double value);
    bool setRows(int id, std::vector<int> rows);  // 段の無い高さと重複は捨てる
    bool renamePad(int id, int pitch, std::string name);  // 空は元の名前に戻す
    bool removePad(int id, int pitch, std::vector<int> rows);  // ノート・音・名前も一緒に消して、残る並びにする
    // ドラムを、まとまり(名前と音の高さ)ごとのトラックに分ける
    bool splitDrums(int id, const std::vector<std::pair<std::string, std::vector<int>>>& groups);
    bool renameTrack(int id, std::string name);  // 変わらなければ false。空は既定の名前に戻す

    // from 以上 to 未満で始まるノートを入れ替える(フォーカスした範囲の編集)。範囲外の指定は捨てる
    // 弾いた音を足す。前からある音は残し、同じ高さで同じ頭の音は置き換える
    bool addNotes(int trackId, const std::vector<Note>& notes);
    bool setNotes(int trackId, double from, double to, const std::vector<Note>& notes);
    bool setChannel(int id, double volume, double pan, bool mute, bool solo);  // 範囲外は丸める
    bool placeStrip(int id, int column, int row);
    void setMaster(double volume);
    const std::vector<Track>& tracks() const { return tracks_; }

    // 読み込み用: 保存されていたトラックをIDごと復元する
    void restoreTrack(Track track);

private:
    std::vector<Effect> copyEffects(const std::vector<Effect>& effects);  // 中身は同じで、番号だけ新しくする
    Track* findTrack(int id);
    bool leaveAutomation(Track& track);
    void detachOutputs(int id);
    std::vector<Effect>* chain(int target);
    SendBus* findSend(int id);
    void assignNumbers();  // 名前の無いトラックに、種類ごとの空いている一番小さい番号を振る

    std::vector<Track> tracks_;
    std::vector<Transpose> transposes_;
    int nextId_ = 1;  // 削除してもIDは使い回さない
    int nextEffect_ = 1;
    int nextSend_ = 1;
};

}  // namespace dropa
