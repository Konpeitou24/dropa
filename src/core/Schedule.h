#pragma once
#include <array>
#include <vector>

#include "Instrument.h"
#include "Project.h"

namespace dropa {

// ギターの曲げと揺れの時刻。guitarPlay の直後は曲の拍、schedule の後は弾いてからの秒
struct GuitarTiming {
    float bendAt = 0.0f;       // 半音・全音を上げ始める
    float releaseAt = -1.0f;   // 戻し始める。負なら指定なし
    float vibratoFrom = 0.0f, vibratoTo = 1e9f;
    bool operator==(const GuitarTiming& o) const {
        return bendAt == o.bendAt && releaseAt == o.releaseAt && vibratoFrom == o.vibratoFrom && vibratoTo == o.vibratoTo;
    }
};

// 再生する音。start と end は曲の先頭からの拍
struct PlayNote {
    double start;
    double end;
    int pitch;
    int track = 0;  // どのトラックの音か
    SamplePtr sample{};  // あればサンプルを鳴らす(無ければ仮音源)
    bool stop = false;   // サンプルを end で止める(手で押さえる)
    bool bass808 = false;
    Bass808Knobs knobs808 = kBass808Knobs;
    float velocity = kNormalVelocity;
    bool guitar = false;  // 内蔵のエレキギター
    int string = 0;      // ギターの弦。0(6弦)〜5(1弦)
    int technique = 0;   // ギターの奏法(Note と同じ)
    int style = 0;       // ギターの弾き方(guitar::Style)
    int slide = 0;       // 滑り始める位置。今の音からの半音
    GuitarTiming timing{};
    bool pedal = false;  // 音ではなくペダル。start で踏み、end で離す(差し込み音源だけが使う)
    bool clip = false;   // 録音した音。大きさを変えず、途中からでも鳴らせる
};

// トラックごとの左右の音量。ミュートとソロはここで反映する
struct ChannelGain {
    int track;
    float left;
    float right;
    std::vector<Effect> inserts{};
    std::array<float, kMaxSends> sends{};  // Mix::sends の並びに対する量
    std::vector<AutoPoint> points{};      // 出力先のオートメーション。空なら動かさない
};

struct Mix {
    std::vector<ChannelGain> channels;  // 曲のトラックと同じ並び
    float master = 1.0f;
    std::vector<Effect> inserts{};  // 全体にかける
    std::vector<SendBus> sends{};
};

std::array<float, kMaxSends> sendAmounts(const Project& project, const Track& track);

Mix mixdown(const Project& project);

// 曲全体を、始まる順の音の並びにする。全トラックのノートをまとめる
std::vector<PlayNote> schedule(const Project& project);

}  // namespace dropa
