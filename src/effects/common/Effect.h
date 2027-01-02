#pragma once
// 内蔵エフェクト共通の VST3 の土台。処理(Dsp)と画面(View)を差し込めば、1本のプラグインになる。
// 処理と操作を同じ部品にまとめている(single component)。OS に依存しない
#include <array>
#include <atomic>
#include <memory>

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

namespace dropa::fx {

using namespace Steinberg;

constexpr int kMaxParams = 192;

// つまみ1つ。値は VST3 に合わせて 0〜1 で持ち、表示や処理の時に plain で直す
struct ParamSpec {
    const char16_t* title;
    const char16_t* unit;
    double initial;  // 0〜1
    int32 steps;     // 0 は連続、1 は切り替え
    bool bypass;
    double (*plain)(double);
    double (*normalized)(double);
    int digits;
};

// 画面に送る動き。音声の側が書き、画面の側が読む(待たせない)
struct Frame {
    float in = 0.0f, out = 0.0f, gain = 1.0f;
    float power = 0.0f;  // 入った音の二乗の平均。使うプラグインだけが入れる
};
// 出ていく音そのもの(左右の平均)。周波数ごとの大きさを画面で出すプラグインだけが入れる
class Scope {
public:
    static constexpr unsigned kSize = 8192;
    void push(float x) {
        const unsigned at = count_.load(std::memory_order_relaxed);
        samples_[at % kSize].store(x, std::memory_order_relaxed);
        count_.store(at + 1, std::memory_order_release);
    }
    unsigned count() const { return count_.load(std::memory_order_acquire); }
    float at(unsigned index) const { return samples_[index % kSize].load(std::memory_order_relaxed); }
    std::atomic<float> sampleRate{48000.0f};

private:
    std::array<std::atomic<float>, kSize> samples_{};
    std::atomic<unsigned> count_{0};
};
// 音の大きさ(LUFS)。測れない間は -100
struct Loudness {
    float momentary = -100.0f, shortTerm = -100.0f, integrated = -100.0f;
};
class History {
public:
    static constexpr unsigned kSize = 512;
    Scope scope;
    // メーター用の最大値。0,1 が入力の左右、2,3 が出力の左右。画面が取ると 0 に戻る
    void meter(int at, float peak) {
        if (peak > meters_[at].load(std::memory_order_relaxed)) meters_[at].store(peak, std::memory_order_relaxed);
    }
    float takeMeter(int at) const { return meters_[at].exchange(0.0f, std::memory_order_relaxed); }
    void setLoudness(const Loudness& l) {
        momentary_.store(l.momentary, std::memory_order_relaxed);
        shortTerm_.store(l.shortTerm, std::memory_order_relaxed);
        integrated_.store(l.integrated, std::memory_order_relaxed);
    }
    Loudness loudness() const {
        return {momentary_.load(std::memory_order_relaxed), shortTerm_.load(std::memory_order_relaxed),
                integrated_.load(std::memory_order_relaxed)};
    }
    // 天井を超えた回数。画面は増えたのを見てランプを点ける
    void reportOver() { overs_.fetch_add(1, std::memory_order_relaxed); }
    unsigned overs() const { return overs_.load(std::memory_order_relaxed); }
    // 画面が全体の測り直しを頼み、音声の側が受け取る
    void requestRestart() const { restarts_.fetch_add(1, std::memory_order_relaxed); }
    unsigned restarts() const { return restarts_.load(std::memory_order_relaxed); }
    void push(const Frame& f) {
        const unsigned at = count_.load(std::memory_order_relaxed);
        Slot& s = slots_[at % kSize];
        s.in.store(f.in, std::memory_order_relaxed);
        s.out.store(f.out, std::memory_order_relaxed);
        s.gain.store(f.gain, std::memory_order_relaxed);
        s.power.store(f.power, std::memory_order_relaxed);
        count_.store(at + 1, std::memory_order_release);
    }
    unsigned count() const { return count_.load(std::memory_order_acquire); }
    Frame at(unsigned index) const {
        const Slot& s = slots_[index % kSize];
        return {s.in.load(std::memory_order_relaxed), s.out.load(std::memory_order_relaxed), s.gain.load(std::memory_order_relaxed),
                s.power.load(std::memory_order_relaxed)};
    }

private:
    struct Slot {
        std::atomic<float> in{0.0f}, out{0.0f}, gain{1.0f}, power{0.0f};
    };
    std::array<Slot, kSize> slots_{};
    std::atomic<unsigned> count_{0};
    std::atomic<float> momentary_{-100.0f}, shortTerm_{-100.0f}, integrated_{-100.0f};
    mutable std::atomic<unsigned> restarts_{0};
    mutable std::array<std::atomic<float>, 4> meters_{};
    std::atomic<unsigned> overs_{0};
};

class Dsp {
public:
    virtual ~Dsp() = default;
    virtual void prepare(double sampleRate, int channels) = 0;  // ここでだけメモリを確保する
    virtual void reset() = 0;
    virtual int latency() const = 0;
    // in と out は同じ場所のこともある。values は 0〜1 のつまみの値
    virtual void process(const float* const* in, float* const* out, int channels, int samples, const double* values, History& history) = 0;
};

class Effect;
struct EffectInfo {
    TUID cid;
    const char* name;
    const ParamSpec* params;
    int paramCount;
    std::unique_ptr<Dsp> (*makeDsp)();
    IPlugView* (*makeView)(Effect&);  // 画面が無ければ nullptr
    const char* category = "Fx|Dynamics";
};
// プラグインごとに1つ用意する
const EffectInfo& effectInfo();

class Effect : public Vst::IComponent, public Vst::IAudioProcessor, public Vst::IEditController {
public:
    explicit Effect(const EffectInfo& info);
    virtual ~Effect();

    // 画面から使う
    const EffectInfo& info() const { return info_; }
    double value(int id) const { return values_[id].load(); }
    const History& history() const { return history_; }
    void beginEdit(int id);
    void performEdit(int id, double normalized);
    void endEdit(int id);

    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override;
    uint32 PLUGIN_API addRef() override;
    uint32 PLUGIN_API release() override;
    tresult PLUGIN_API initialize(FUnknown*) override { return kResultOk; }
    tresult PLUGIN_API terminate() override;

    tresult PLUGIN_API getControllerClassId(TUID) override { return kNotImplemented; }
    tresult PLUGIN_API setIoMode(Vst::IoMode) override { return kResultOk; }
    int32 PLUGIN_API getBusCount(Vst::MediaType type, Vst::BusDirection) override { return type == Vst::kAudio ? 1 : 0; }
    tresult PLUGIN_API getBusInfo(Vst::MediaType, Vst::BusDirection, int32, Vst::BusInfo&) override;
    tresult PLUGIN_API getRoutingInfo(Vst::RoutingInfo&, Vst::RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus(Vst::MediaType, Vst::BusDirection, int32, TBool) override { return kResultOk; }
    tresult PLUGIN_API setActive(TBool state) override;
    tresult PLUGIN_API setState(IBStream* stream) override;
    tresult PLUGIN_API getState(IBStream* stream) override;

    tresult PLUGIN_API setBusArrangements(Vst::SpeakerArrangement* in, int32 ins, Vst::SpeakerArrangement* out, int32 outs) override;
    tresult PLUGIN_API getBusArrangement(Vst::BusDirection, int32 index, Vst::SpeakerArrangement& arrangement) override;
    tresult PLUGIN_API canProcessSampleSize(int32 size) override { return size == Vst::kSample32 ? kResultTrue : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return static_cast<uint32>(dsp_->latency()); }
    tresult PLUGIN_API setupProcessing(Vst::ProcessSetup& setup) override;
    tresult PLUGIN_API setProcessing(TBool) override { return kResultOk; }
    tresult PLUGIN_API process(Vst::ProcessData& data) override;
    uint32 PLUGIN_API getTailSamples() override { return static_cast<uint32>(dsp_->latency()); }

    tresult PLUGIN_API setComponentState(IBStream* stream) override { return setState(stream); }
    int32 PLUGIN_API getParameterCount() override { return info_.paramCount; }
    tresult PLUGIN_API getParameterInfo(int32 index, Vst::ParameterInfo& out) override;
    tresult PLUGIN_API getParamStringByValue(Vst::ParamID id, Vst::ParamValue value, Vst::String128 text) override;
    tresult PLUGIN_API getParamValueByString(Vst::ParamID id, Vst::TChar* text, Vst::ParamValue& value) override;
    Vst::ParamValue PLUGIN_API normalizedParamToPlain(Vst::ParamID id, Vst::ParamValue value) override;
    Vst::ParamValue PLUGIN_API plainParamToNormalized(Vst::ParamID id, Vst::ParamValue plain) override;
    Vst::ParamValue PLUGIN_API getParamNormalized(Vst::ParamID id) override;
    tresult PLUGIN_API setParamNormalized(Vst::ParamID id, Vst::ParamValue value) override;
    tresult PLUGIN_API setComponentHandler(Vst::IComponentHandler* handler) override;
    IPlugView* PLUGIN_API createView(FIDString name) override;

private:
    bool valid(Vst::ParamID id) const { return id < static_cast<Vst::ParamID>(info_.paramCount); }
    void readChanges(Vst::IParameterChanges* changes);

    const EffectInfo& info_;
    std::unique_ptr<Dsp> dsp_;
    std::array<std::atomic<double>, kMaxParams> values_{};
    History history_;
    Vst::IComponentHandler* handler_ = nullptr;
    Vst::SpeakerArrangement arrangement_;
    double sampleRate_ = 48000.0;
    std::atomic<uint32> refs_{1};
};

}  // namespace dropa::fx
