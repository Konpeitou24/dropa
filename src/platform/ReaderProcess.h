#pragma once
// 先読み専用の音源を、別のプロセスで動かす。同じ音源を何本並べても中のデータが混ざらず、落ちても本体は無事。
// やり取りは共有メモリと2つの合図。状態は大きくなりうるので、一時ファイルで渡す
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <windows.h>

#include "../core/IErrorLog.h"
#include "../core/Instrument.h"
#include "../core/PluginRef.h"

namespace dropa::platform {

// `--read-ahead 名前 親のプロセスID` で起動された時の仕事。そうでなければ false
bool runReadAheadProcess();

class RemoteInstrument : public IInstrument {
public:
    // 起動か読み込みに失敗したら nullptr。plugin の path は読み込める場所にしておく
    static std::shared_ptr<RemoteInstrument> start(const PluginRef& plugin, const std::filesystem::path& folder, IErrorLog& log);
    ~RemoteInstrument() override;
    RemoteInstrument(const RemoteInstrument&) = delete;
    RemoteInstrument& operator=(const RemoteInstrument&) = delete;

    void prepare(double sampleRate, int maxFrames) override;
    void reset() override;  // 落ちていたら、ここで起動し直す
    void setTempo(double bpm) override;
    void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override;
    void setState(const std::string& component, const std::string& controller);
    bool broken() const noexcept override;  // 落ちたか固まった。reset で起動し直せる

private:
    struct Link;
    RemoteInstrument(PluginRef plugin, std::filesystem::path folder, IErrorLog& log);
    bool launch();       // 以下は mutex_ を持って呼ぶ
    void sendPrepare();

    PluginRef plugin_;
    std::filesystem::path folder_;
    IErrorLog& log_;
    mutable std::mutex mutex_;  // 画面と先読みのスレッドから呼ばれる
    std::unique_ptr<Link> link_;
    double sampleRate_ = 0.0, tempo_ = 120.0;
    int maxFrames_ = 0;
};

}  // namespace dropa::platform
