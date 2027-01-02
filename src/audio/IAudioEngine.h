#pragma once
#include <cstdint>
#include <vector>

#include "../core/AudioConfig.h"
#include "../core/Player.h"
#include "../core/Schedule.h"
#include "../core/Take.h"

namespace dropa {

// 音を出す相手。テストでは偽物に差し替える。
class IAudioEngine {
public:
    virtual ~IAudioEngine() = default;
    virtual bool play(double from) = 0;  // from 拍目から再生する。音声出力を開けなければ false
    virtual void stop() = 0;
    virtual int rate() const { return 48000; }  // 出力の速さ。書き出しも同じ速さで作る
    virtual void unload() {}  // 曲を閉じた: 再生を止めて、持っている音を手放す
    virtual bool isPlaying() const = 0;  // 出力先が抜けた場合なども false になる
    virtual void setBpm(double bpm) = 0;
    virtual void setClickEnabled(bool enabled) = 0;
    virtual void setLoop(double, double) {}  // from〜to 拍を繰り返す(to が from 以下なら解除)
    virtual long long beat() const = 0;
    virtual double position() const { return static_cast<double>(beat()); }  // 今、耳に届いている位置(拍)
    virtual void setNotes(std::vector<PlayNote> notes) = 0;  // 鳴らす音。再生中でも差し替えられる
    virtual void setMix(Mix mix) = 0;                      // 音量など。再生中でも差し替えられる
    virtual void setInstruments(const Instruments&) {}      // トラックに差し込む音源
    virtual void setEffectPlugins(const EffectPlugins&) {}  // インサートに差す VST3
    virtual void setReaders(const Readers&) {}              // 差し込み音源を先読みする相手。次の setNotes から効く
    virtual void silence() {}  // 鳴っている音を、余韻まで全部消す。再生は止めてから呼ぶ
    virtual void pauseReading() {}                          // 先読みの音源を触る前に手を止める
    virtual void setMonitoring(bool) {}  // 止まっていても出力を開けて、差し込み音源を動かし続ける
    virtual Levels takeLevels() = 0;                        // メーター用
    virtual std::vector<TrackWave> takeWaves() { return {}; }  // 先読みできた波形の、変わった分
    virtual void resetWaves() {}                              // 次は全部渡し直す
    virtual bool wavesPending() const { return false; }       // まだ作っている途中
    virtual int loading() const { return -1; }              // 先読み待ちなら 0〜99
    virtual bool timedOut() const { return false; }           // 再生中に音の準備が間に合わなくなった
    // 先読みの設定: everyTrack = 速さ優先、capBytes = ディスクの上限、waitSeconds = 再生中に待てる長さ
    virtual void setCacheOptions(bool, std::uint64_t, double) {}
    virtual std::uint64_t cacheBytes() { return 0; }  // ディスクで使っている大きさ
    virtual void clearCache() {}
    // 出力の方式や機器を変える。probe なら実際に開いて、選べるものと結果を返す。再生は止まる
    virtual AudioStatus setAudio(const AudioConfig&, bool /*probe*/) { return {}; }
    virtual AudioStatus audioDevices(const std::string& /*mode*/) { return {}; }  // 開かずに機器の名前だけ
    virtual void openAudioPanel() {}  // 機器の設定画面
    virtual void countIn(int) {}                      // 次の play は、この拍数を数えてから曲を始める
    virtual double countRemaining() const { return 0.0; }  // 残りの拍
    virtual bool startRecording() { return false; }  // 再生中に呼ぶ。入力を開けなければ false
    virtual Take stopRecording() { return {}; }
    virtual bool recording() const { return false; }  // false は、入力が切れた
    virtual Progress recordingProgress() { return {}; }
    // 打ち込み中の試し聞き。再生の有無に関係なく、seconds 秒だけ押さえて鳴らす
    virtual void audition(const PlayNote& note, double seconds, Mix mix) = 0;
};

}  // namespace dropa
