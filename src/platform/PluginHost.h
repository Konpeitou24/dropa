#pragma once
#include <windows.h>

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../core/IErrorLog.h"
#include "../viewmodel/IPluginHost.h"
#include "PluginEditor.h"

namespace dropa::platform {

// `--scan-plugin 出力先 場所` で起動された時の仕事(中身を調べて書くだけ)。そうでなければ false
bool runPluginScanProcess();

// 音源を読み込むだけ(状態は入れない)。先読みのプロセスも使う。読めなければ nullptr
std::shared_ptr<vst3::Instrument> openPlugin(const std::string& path, const std::string& classId, bool effect = false);

// VST3 を実際に読み込む側。中身の調査は別のプロセスで行う(落ちても本体は無事)
class PluginHost : public IPluginHost {
public:
    PluginHost(IErrorLog& log, std::filesystem::path folder, HWND owner, std::filesystem::path bundled = {});
    ~PluginHost() override;

    std::shared_ptr<IInstrument> load(const PluginRef& plugin) override;
    std::shared_ptr<IInstrument> loadReader(const PluginRef& plugin) override;
    bool isolated(const IInstrument& instrument) const override;
    bool blocked(const PluginRef& plugin) const override;
    void unblock(const std::string& path) override;
    std::pair<std::string, std::string> state(IInstrument& instrument) override;
    void restore(IInstrument& instrument, const std::string& component, const std::string& controller) override;
    bool openEditor(const std::shared_ptr<IInstrument>& instrument, const std::string& title) override;
    void closeEditor(IInstrument& instrument) override;
    void setOnEdit(std::function<void()> edited) override { edited_ = std::move(edited); }
    void scan(const std::vector<std::string>& paths) override;
    std::vector<FoundPlugin> found() const override;
    bool scanning() const override { return working_ || fresh_; }
    bool takeFound() override { return fresh_.exchange(false); }

private:
    PluginRef located(const PluginRef& plugin) const;  // 読み込む場所を決めた指定

    struct Known {
        long long stamp = 0;  // 調べた時の更新日時。変わったら調べ直す
        std::vector<FoundPlugin> parts;
    };
    void work();  // 調査のスレッド
    bool examine(const std::string& path, int slot, std::vector<FoundPlugin>& parts);
    void learn(const std::string& path, Known known);
    void remember();

    IErrorLog& log_;
    std::filesystem::path folder_;
    std::filesystem::path bundled_;  // 同梱のエフェクト
    HWND owner_;
    std::function<void()> edited_;
    std::vector<std::unique_ptr<PluginEditor>> editors_;

    mutable std::mutex mutex_;  // known_ queue_ listed_
    std::map<std::string, Known> known_;
    std::vector<std::string> queue_, listed_;
    std::set<std::string> blocked_;  // 読み込み中に落ちた物(場所 + 更新日時)
    std::thread thread_;
    std::atomic<bool> working_{false}, fresh_{false}, quit_{false};
};

}  // namespace dropa::platform
