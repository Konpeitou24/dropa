#pragma once
#include <string>

#include "Release.h"

namespace dropa {

enum class UpdateState {
    Unsupported,  // 手元でビルドした版。公開版で上書きしない
    Store,        // Microsoft Store 版。更新は Store が行う
    Idle,
    Checking,
    Latest,
    Available,  // 新しい版がある。取得は利用者が押してから
    Downloading,
    Ready,  // 取得して照合まで済み。入れ替えて再起動できる
    Failed,
};

struct UpdateStatus {
    UpdateState state = UpdateState::Unsupported;
    std::string current;  // 動いている版
    std::string next;     // 見つかった新しい版
    std::string notes;    // その版の変更点
    int percent = 0;      // 取得の進み

    bool operator==(const UpdateStatus& other) const {
        return state == other.state && current == other.current && next == other.next && notes == other.notes && percent == other.percent;
    }
};

class IUpdater {
public:
    virtual ~IUpdater() = default;
    virtual UpdateStatus status() const = 0;
    virtual void check(Channel channel) = 0;  // 裏で確認する(取得はしない)
    virtual void download() = 0;              // 見つかった版を裏で取得して照合する
    virtual bool apply() = 0;  // 入れ替えて新しい版を起動する。成功したら、呼んだ側は終了する
};

}  // namespace dropa
