#pragma once
// テスト用の小さな VST3 音源。押さえている間、強さ×音量の値を左右に出す
#include <cstdlib>
#include <cstring>

#include "../src/plugin/Vst3Instrument.h"

namespace fake {

using namespace Steinberg;
using namespace Steinberg::Vst;

inline const TUID kSynthId = INLINE_UID(0x11111111, 0x22222222, 0x33333333, 0x44444444);
constexpr const char* kSynthHex = "11111111222222223333333344444444";

inline const TUID kEffectId = INLINE_UID(0x55555555, 0x66666666, 0x77777777, 0x88888888);
constexpr const char* kEffectHex = "55555555666666667777777788888888";

// effect なら、入った音に音量をかけて返すエフェクトになる
class Synth : public IComponent, public IAudioProcessor, public IEditController {
public:
    explicit Synth(bool effect = false) : effect_(effect) {}
    tresult PLUGIN_API queryInterface(const TUID iid, void** out) override {
        *out = nullptr;
        if (FUnknownPrivate::iidEqual(iid, IComponent::iid)) *out = static_cast<IComponent*>(this);
        else if (FUnknownPrivate::iidEqual(iid, IAudioProcessor::iid)) *out = static_cast<IAudioProcessor*>(this);
        else if (FUnknownPrivate::iidEqual(iid, IEditController::iid)) *out = static_cast<IEditController*>(this);
        if (!*out) return kNoInterface;
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++count_; }
    uint32 PLUGIN_API release() override {
        const uint32 left = --count_;
        if (!left) delete this;
        return left;
    }
    tresult PLUGIN_API initialize(FUnknown*) override { return kResultOk; }
    tresult PLUGIN_API terminate() override { return kResultOk; }
    tresult PLUGIN_API getControllerClassId(TUID) override { return kNotImplemented; }
    tresult PLUGIN_API setIoMode(IoMode) override { return kResultOk; }
    int32 PLUGIN_API getBusCount(MediaType type, BusDirection dir) override {
        if (effect_) return type == kAudio ? 1 : 0;
        return type == kAudio ? (dir == kOutput ? 2 : 0) : (dir == kInput ? 1 : 0);
    }
    tresult PLUGIN_API getBusInfo(MediaType, BusDirection, int32, BusInfo& info) override {
        info.channelCount = 2;
        return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&, RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus(MediaType, BusDirection, int32, TBool) override { return kResultOk; }
    // 有効と無効の切り替えでは声が止まらない音源(Vital など)のまねをする
    tresult PLUGIN_API setActive(TBool) override { return kResultOk; }
    tresult PLUGIN_API setState(IBStream* state) override {
        int32 done = 0;
        float gain = 0.0f;
        if (state->read(&gain, sizeof(gain), &done) == kResultOk && done == sizeof(gain)) gain_ = gain;
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* state) override {
        int32 done = 0;
        float gain = gain_;
        return state->write(&gain, sizeof(gain), &done);
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*, int32, SpeakerArrangement*, int32) override { return kResultOk; }
    tresult PLUGIN_API getBusArrangement(BusDirection, int32, SpeakerArrangement&) override { return kNotImplemented; }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override { return size == kSample32 ? kResultOk : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return 0; }
    tresult PLUGIN_API setupProcessing(ProcessSetup&) override { return kResultOk; }
    tresult PLUGIN_API setProcessing(TBool) override { return kResultOk; }
    uint32 PLUGIN_API getTailSamples() override { return 0; }
    tresult PLUGIN_API process(ProcessData& data) override {
        if (IParameterChanges* changes = data.inputParameterChanges) {
            for (int32 i = 0; i < changes->getParameterCount(); ++i) {
                IParamValueQueue* queue = changes->getParameterData(i);
                int32 offset = 0;
                ParamValue value = 0.0;
                if (queue->getPoint(queue->getPointCount() - 1, offset, value) == kResultOk) gain_ = static_cast<float>(value);
            }
        }
        const int32 events = data.inputEvents ? data.inputEvents->getEventCount() : 0;
        int32 at = 0;
        for (int32 sample = 0; sample < data.numSamples; ++sample) {
            for (; at < events; ++at) {
                Event event{};
                data.inputEvents->getEvent(at, event);
                if (event.sampleOffset > sample) break;
                // 高さ 0 の音は、落ちる音源のまね(子プロセスのテスト用)
                if (event.type == Event::kNoteOnEvent && event.noteOn.pitch == 0) std::_Exit(3);
                if (event.type == Event::kNoteOnEvent) held_ = event.noteOn.velocity;
                if (event.type == Event::kNoteOffEvent) held_ = 0.0f;
            }
            for (int32 channel = 0; channel < data.outputs[0].numChannels; ++channel) {
                const float source = effect_ ? data.inputs[0].channelBuffers32[channel][sample] : held_;
                data.outputs[0].channelBuffers32[channel][sample] = source * gain_;
            }
        }
        return kResultOk;
    }
    tresult PLUGIN_API setComponentState(IBStream*) override { return kResultOk; }
    int32 PLUGIN_API getParameterCount() override { return 1; }
    tresult PLUGIN_API getParameterInfo(int32, ParameterInfo&) override { return kResultOk; }
    tresult PLUGIN_API getParamStringByValue(ParamID, ParamValue, String128) override { return kNotImplemented; }
    tresult PLUGIN_API getParamValueByString(ParamID, TChar*, ParamValue&) override { return kNotImplemented; }
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID, ParamValue v) override { return v; }
    ParamValue PLUGIN_API plainParamToNormalized(ParamID, ParamValue v) override { return v; }
    ParamValue PLUGIN_API getParamNormalized(ParamID) override { return gain_; }
    tresult PLUGIN_API setParamNormalized(ParamID, ParamValue) override { return kResultOk; }
    tresult PLUGIN_API setComponentHandler(IComponentHandler* handler) override {
        handler_ = handler;
        return kResultOk;
    }
    IPlugView* PLUGIN_API createView(FIDString) override { return nullptr; }

private:
    virtual ~Synth() = default;
    uint32 count_ = 1;
    float held_ = 0.0f;
    float gain_ = 0.5f;
    IComponentHandler* handler_ = nullptr;
    bool effect_ = false;
};

class Factory : public IPluginFactory2 {
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** out) override {
        *out = nullptr;
        if (!FUnknownPrivate::iidEqual(iid, IPluginFactory2::iid)) return kNoInterface;
        *out = static_cast<IPluginFactory2*>(this);
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* info) override {
        std::strcpy(info->vendor, "Dropa");
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 2; }
    tresult PLUGIN_API getClassInfo(int32 index, PClassInfo* info) override {
        std::memcpy(info->cid, index ? kEffectId : kSynthId, sizeof(TUID));
        std::strcpy(info->category, kVstAudioEffectClass);
        std::strcpy(info->name, index ? "Fake Effect" : "Fake Synth");
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 index, PClassInfo2* info) override {
        std::memcpy(info->cid, index ? kEffectId : kSynthId, sizeof(TUID));
        std::strcpy(info->category, kVstAudioEffectClass);
        std::strcpy(info->name, index ? "Fake Effect" : "Fake Synth");
        std::strcpy(info->subCategories, index ? "Fx|Tools" : "Instrument|Synth");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid, FIDString iid, void** out) override {
        *out = nullptr;
        const bool effect = std::memcmp(cid, kEffectId, sizeof(TUID)) == 0;
        if (!effect && std::memcmp(cid, kSynthId, sizeof(TUID)) != 0) return kResultFalse;
        Synth* synth = new Synth(effect);
        const tresult result = synth->queryInterface(reinterpret_cast<const char*>(iid), out);
        synth->release();
        return result;
    }
};

}  // namespace fake
