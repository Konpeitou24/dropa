#pragma once
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "../core/IErrorLog.h"
#include "../core/IUpdater.h"
#include "../core/Release.h"

namespace dropa::platform {

// GitHub の Releases から公開版を取得する(自前のサーバーは持たない)
class Updater : public IUpdater {
public:
    // version が空なら手元のビルドなので、何もしない。workFolder は取得した物の置き場
    Updater(IErrorLog& log, std::filesystem::path workFolder, std::string version);
    ~Updater() override;

    UpdateStatus status() const override;
    void check() override;
    bool apply() override;
    bool restarting() const { return restarting_; }  // 新しい版を起動したので、窓を閉じる

private:
    void run();
    bool fetch(const Release& release);
    void set(UpdateState state);

    IErrorLog& log_;
    std::filesystem::path work_;
    mutable std::mutex mutex_;
    UpdateStatus status_;
    std::thread worker_;
    std::atomic<bool> cancel_{false};
    bool restarting_ = false;
};

// 更新で起動された時は前の版の終了を待ち、残った古いファイルを消す
void finishUpdate(const wchar_t* commandLine);

}  // namespace dropa::platform
