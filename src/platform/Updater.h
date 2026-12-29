#pragma once
#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "../core/IErrorLog.h"
#include "../core/IUpdater.h"
#include "../core/Release.h"

namespace dropa::platform {

// GitHub の Releases から公開版を取得する(自前のサーバーは持たない)
class Updater : public IUpdater {
public:
    // version が空なら手元のビルド、store なら Store 版なので、何もしない。workFolder は取得した物の置き場
    Updater(IErrorLog& log, std::filesystem::path workFolder, std::string version, bool store);
    ~Updater() override;

    UpdateStatus status() const override;
    void check(Channel channel) override;
    void download() override;
    bool apply() override;
    bool restarting() const { return restarting_; }  // 新しい版を起動したので、窓を閉じる

private:
    void refresh();                    // 裏の側: 選ばれている種類で確認する
    UpdateState run(Channel channel);  // 確認。終わった時の状態を返す
    bool finish(UpdateState state, Channel used);  // 途中で種類が変わっていたら false(やり直す)
    bool fetch(const Release& release);
    void set(UpdateState state);

    IErrorLog& log_;
    std::filesystem::path work_;
    mutable std::mutex mutex_;
    UpdateStatus status_;
    std::optional<Release> release_;   // 見つかった新しい版
    Channel channel_ = Channel::Stable;  // 選ばれている種類
    std::thread worker_;
    std::atomic<bool> cancel_{false};
    bool restarting_ = false;
};

// 更新で起動された時は前の版の終了を待ち、残った古いファイルを消す
void finishUpdate(const wchar_t* commandLine);

}  // namespace dropa::platform
