#pragma once
#include <vector>

#include "../core/Schedule.h"

namespace dropa {

// 音を出す相手。テストでは偽物に差し替える。
class IAudioEngine {
public:
    virtual ~IAudioEngine() = default;
    virtual bool play() = 0;  // 先頭から再生する。音声出力を開けなければ false
    virtual void stop() = 0;
    virtual bool isPlaying() const = 0;  // 出力先が抜けた場合なども false になる
    virtual void setBpm(double bpm) = 0;
    virtual void setClickEnabled(bool enabled) = 0;
    virtual long long beat() const = 0;
    virtual void setNotes(std::vector<PlayNote> notes) = 0;  // 鳴らす音。再生中でも差し替えられる
};

}  // namespace dropa
