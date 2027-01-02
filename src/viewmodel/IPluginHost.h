#pragma once
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../core/Instrument.h"
#include "../core/Project.h"

namespace dropa {

// 調べて分かった、中の部品ひとつ
struct FoundPlugin {
    std::string path, classId, name, vendor;
    std::string category;  // 音源のツリーの分類
    bool instrument = false;
};

// VST3 を扱う側。テストでは偽物に差し替える
class IPluginHost {
public:
    virtual ~IPluginHost() = default;
    virtual std::shared_ptr<IInstrument> load(const PluginRef& plugin) = 0;  // 読めなければ nullptr
    // 先読み専用の音源。できれば別のプロセスで動かす
    virtual std::shared_ptr<IInstrument> loadReader(const PluginRef& plugin) { return load(plugin); }
    virtual bool isolated(const IInstrument&) const { return false; }  // 別のプロセスで動くか
    virtual bool blocked(const PluginRef&) const { return false; }  // 前に読み込みで落ちたので止めている
    virtual void unblock(const std::string&) {}                    // 利用者が選び直した
    virtual std::pair<std::string, std::string> state(IInstrument& instrument) = 0;  // {処理側, 操作側}
    virtual void restore(IInstrument&, const std::string& /*component*/, const std::string& /*controller*/) {}
    virtual bool openEditor(const std::shared_ptr<IInstrument>& instrument, const std::string& title) = 0;
    virtual void closeEditor(IInstrument& instrument) = 0;
    virtual void setOnEdit(std::function<void()> edited) = 0;  // 音源の画面で何か変えた
    // 中身の調査。裏で進み、分かった分は found に増える
    virtual void scan(const std::vector<std::string>& paths) = 0;
    virtual std::vector<FoundPlugin> found() const = 0;
    virtual bool scanning() const = 0;  // まだ調べているか、知らせていない分がある
    virtual bool takeFound() = 0;       // 前に呼んでから増えた
};

// 読み込めなかった音源の代わり。設定は残したまま、何も鳴らさない
class SilentInstrument : public IInstrument {
public:
    void prepare(double, int) override {}
    void reset() override {}
    void process(const NoteEvent*, std::size_t, float*, float*, int) noexcept override {}
};

}  // namespace dropa
