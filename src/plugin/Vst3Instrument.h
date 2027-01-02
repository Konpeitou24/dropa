#pragma once
#include <array>
#include <atomic>
#include <bitset>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include "../core/Effects.h"
#include "../core/Instrument.h"
#include "Vst3Objects.h"

namespace dropa::vst3 {

// 部品の中の、音源ひとつ
struct ClassEntry {
    std::string id;  // クラスID(16進 32 文字)
    std::string name;
    std::string vendor;
    std::string categories;  // "Instrument|Synth" のような並び
    bool instrument = false;
};
std::vector<ClassEntry> listClasses(Steinberg::IPluginFactory& factory);

// 保存する状態: 処理側と操作側
struct State {
    std::string component;
    std::string controller;
};

// VST3 を、音源(IInstrument)かエフェクト(EffectUnit)にする。作る・消す・状態・画面は画面側のスレッドから、process は音声スレッドから
class Instrument : public IInstrument, public EffectUnit, private Object<Steinberg::Vst::IComponentHandler> {
public:
    // module は、部品を読み込んだままにしておく持ち手。作れなければ nullptr
    static std::shared_ptr<Instrument> create(Steinberg::IPluginFactory& factory, const std::string& classId,
                                              std::shared_ptr<void> module, bool effect = false);
    ~Instrument() override;

    void prepare(double sampleRate, int maxFrames) override;
    void reset() override;
    void process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override;
    // エフェクトとして: left と right をその場で差し替える
    void prepare(double sampleRate) override;
    void process(double bpm, float* left, float* right, int frames) noexcept override;

    void setTempo(double bpm) override { tempo_ = bpm; }
    void setOffline(bool offline) override { mode_ = offline ? Steinberg::Vst::kOffline : Steinberg::Vst::kRealtime; }
    State state();
    void setState(const State& state);
    bool failed() const { return failed_; }  // 処理の中で落ちた。以後は無音
    Steinberg::IPlugView* createView();      // 無ければ nullptr。返した物は呼んだ側が release する
    void setOnEdit(std::function<void()> edited) { edited_ = std::move(edited); }  // 画面のつまみが動いた

private:
    Instrument() = default;
    bool setup(Steinberg::IPluginFactory& factory, const Steinberg::TUID classId);
    void activate(bool on);
    void drain();              // 押さえたままの鍵盤とペダルを離して、余韻が消えるまで空回しする
    void clear(int frames) noexcept;   // 全部のバスを無音にする
    void takeEdits() noexcept;         // 画面で回したつまみを、処理へ渡す分に移す
    void run(int frames) noexcept;
    void change(Steinberg::Vst::ParamID id, double value) noexcept;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override;
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override;
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32) override { return Steinberg::kResultOk; }

    std::shared_ptr<void> module_;  // いちばん先に作り、いちばん後に放す
    HostApplication host_;
    Steinberg::Vst::IComponent* component_ = nullptr;
    Steinberg::Vst::IAudioProcessor* processor_ = nullptr;
    Steinberg::Vst::IEditController* controller_ = nullptr;
    bool separate_ = false;  // 操作側が別の部品

    std::mutex lock_;  // 支度と処理が重ならないように。処理側は待たない
    bool active_ = false;
    double sampleRate_ = 0.0;
    int maxFrames_ = 0;
    Steinberg::int32 mode_ = Steinberg::Vst::kRealtime;
    std::atomic<double> tempo_{120.0};
    std::atomic<bool> failed_{false};
    std::function<void()> edited_;

    // 画面で回したつまみ: 画面側が積み、音声側が取る
    static constexpr std::size_t kEdits = 512;
    struct Edit {
        Steinberg::Vst::ParamID id;
        double value;
    };
    std::array<Edit, kEdits> edits_{};
    std::atomic<std::size_t> written_{0}, read_{0};

    // 支度や保存と重なって渡せなかった「離す」とペダル。次の回で渡す(音が鳴りっぱなしにならないように)。音声側だけが使う
    static constexpr std::size_t kHeldBack = 256;
    std::array<NoteEvent, kHeldBack> later_{};
    std::size_t laterCount_ = 0;

    // 音源に渡したままの鍵盤とペダル。音を作るのを途中でやめると、離す合図が届かないまま残る
    std::bitset<128> down_;
    bool pedalHeld_ = false;
    bool ringing_ = false;  // 前の回に音が出ていた

    Events events_;
    ParameterChanges changes_;
    Steinberg::Vst::ProcessContext context_{};
    Steinberg::Vst::ProcessData data_;
    std::vector<Steinberg::Vst::AudioBusBuffers> inputs_, outputs_;
    std::vector<std::vector<float>> buffers_;   // 全部のバスの全チャンネル
    std::vector<std::vector<float*>> pointers_;  // バスごと
    int mainOutput_ = -1;
    bool effect_ = false;
    Steinberg::Vst::ParamID pedal_ = Steinberg::Vst::kNoParamId;  // ダンパーペダルのつまみ
};

}  // namespace dropa::vst3
