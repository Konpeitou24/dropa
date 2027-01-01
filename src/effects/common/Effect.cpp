#include "Effect.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pluginterfaces/vst/vstspeaker.h"

namespace dropa::fx {
namespace {

constexpr uint32 kStateMagic = 0x58465044;  // "DPFX"

void copyText(Vst::TChar* out, const char16_t* text) {
    int i = 0;
    for (; i < 127 && text[i]; ++i) out[i] = static_cast<Vst::TChar>(text[i]);
    out[i] = 0;
}

double clamp01(double v) { return std::isfinite(v) ? (std::min)(1.0, (std::max)(0.0, v)) : 0.0; }

bool readAll(IBStream* stream, void* data, int32 size) {
    int32 done = 0;
    return stream->read(data, size, &done) == kResultOk && done == size;
}

}  // namespace

Effect::Effect(const EffectInfo& info) : info_(info), dsp_(info.makeDsp()), arrangement_(Vst::SpeakerArr::kStereo) {
    for (int i = 0; i < info_.paramCount; ++i) values_[i] = info_.params[i].initial;
    dsp_->prepare(sampleRate_, 2);
}

Effect::~Effect() {
    if (handler_) handler_->release();
}

tresult PLUGIN_API Effect::queryInterface(const TUID iid, void** object) {
    using namespace FUnknownPrivate;
    *object = nullptr;
    if (iidEqual(iid, FUnknown::iid) || iidEqual(iid, IPluginBase::iid) || iidEqual(iid, Vst::IComponent::iid))
        *object = static_cast<Vst::IComponent*>(this);
    else if (iidEqual(iid, Vst::IAudioProcessor::iid))
        *object = static_cast<Vst::IAudioProcessor*>(this);
    else if (iidEqual(iid, Vst::IEditController::iid))
        *object = static_cast<Vst::IEditController*>(this);
    else
        return kNoInterface;
    addRef();
    return kResultOk;
}

uint32 PLUGIN_API Effect::addRef() { return ++refs_; }
uint32 PLUGIN_API Effect::release() {
    const uint32 left = --refs_;
    if (left == 0) delete this;
    return left;
}

tresult PLUGIN_API Effect::terminate() {
    setComponentHandler(nullptr);
    return kResultOk;
}

tresult PLUGIN_API Effect::getBusInfo(Vst::MediaType type, Vst::BusDirection direction, int32 index, Vst::BusInfo& bus) {
    if (type != Vst::kAudio || index != 0) return kInvalidArgument;
    bus = {};
    bus.mediaType = type;
    bus.direction = direction;
    bus.channelCount = Vst::SpeakerArr::getChannelCount(arrangement_);
    copyText(bus.name, direction == Vst::kInput ? u"Input" : u"Output");
    bus.busType = Vst::kMain;
    bus.flags = Vst::BusInfo::kDefaultActive;
    return kResultOk;
}

tresult PLUGIN_API Effect::setBusArrangements(Vst::SpeakerArrangement* in, int32 ins, Vst::SpeakerArrangement* out, int32 outs) {
    if (ins != 1 || outs != 1 || !in || !out || in[0] != out[0]) return kResultFalse;
    if (in[0] != Vst::SpeakerArr::kMono && in[0] != Vst::SpeakerArr::kStereo) return kResultFalse;
    arrangement_ = in[0];
    return kResultTrue;
}

tresult PLUGIN_API Effect::getBusArrangement(Vst::BusDirection, int32 index, Vst::SpeakerArrangement& arrangement) {
    if (index != 0) return kInvalidArgument;
    arrangement = arrangement_;
    return kResultOk;
}

tresult PLUGIN_API Effect::setupProcessing(Vst::ProcessSetup& setup) {
    if (setup.symbolicSampleSize != Vst::kSample32 || !(setup.sampleRate > 0.0)) return kResultFalse;
    sampleRate_ = setup.sampleRate;
    dsp_->prepare(sampleRate_, 2);
    return kResultOk;
}

tresult PLUGIN_API Effect::setActive(TBool state) {
    if (state) dsp_->reset();
    return kResultOk;
}

void Effect::readChanges(Vst::IParameterChanges* changes) {
    if (!changes) return;
    const int32 count = changes->getParameterCount();
    for (int32 i = 0; i < count; ++i) {
        Vst::IParamValueQueue* queue = changes->getParameterData(i);
        if (!queue || !valid(queue->getParameterId()) || queue->getPointCount() <= 0) continue;
        int32 offset = 0;
        Vst::ParamValue value = 0.0;
        if (queue->getPoint(queue->getPointCount() - 1, offset, value) == kResultOk)
            values_[queue->getParameterId()] = clamp01(value);
    }
}

tresult PLUGIN_API Effect::process(Vst::ProcessData& data) {
    readChanges(data.inputParameterChanges);
    if (data.numSamples <= 0 || data.numInputs < 1 || data.numOutputs < 1) return kResultOk;
    const Vst::AudioBusBuffers& in = data.inputs[0];
    Vst::AudioBusBuffers& out = data.outputs[0];
    const int channels = (std::min)({static_cast<int>(in.numChannels), static_cast<int>(out.numChannels), 2});
    if (channels <= 0 || !in.channelBuffers32 || !out.channelBuffers32) return kResultOk;
    double values[kMaxParams] = {};
    for (int i = 0; i < info_.paramCount; ++i) values[i] = values_[i];
    dsp_->process(in.channelBuffers32, out.channelBuffers32, channels, data.numSamples, values, history_);
    out.silenceFlags = 0;  // 遅れて出る音があるので、入力が無音でも無音とは言えない
    return kResultOk;
}

tresult PLUGIN_API Effect::getState(IBStream* stream) {
    if (!stream) return kInvalidArgument;
    uint32 head[2] = {kStateMagic, static_cast<uint32>(info_.paramCount)};
    int32 done = 0;
    if (stream->write(head, sizeof(head), &done) != kResultOk) return kResultFalse;
    for (int i = 0; i < info_.paramCount; ++i) {
        double value = values_[i];
        if (stream->write(&value, sizeof(value), &done) != kResultOk) return kResultFalse;
    }
    return kResultOk;
}

tresult PLUGIN_API Effect::setState(IBStream* stream) {
    if (!stream) return kInvalidArgument;
    uint32 head[2] = {};
    if (!readAll(stream, head, sizeof(head)) || head[0] != kStateMagic || head[1] > kMaxParams) return kResultFalse;
    // つまみが増えた版でも読めるように、書かれていない分は初期値にする
    double values[kMaxParams] = {};
    for (int i = 0; i < info_.paramCount; ++i) values[i] = info_.params[i].initial;
    for (uint32 i = 0; i < head[1]; ++i) {
        double value = 0.0;
        if (!readAll(stream, &value, sizeof(value))) return kResultFalse;
        if (i < static_cast<uint32>(info_.paramCount)) values[i] = clamp01(value);
    }
    for (int i = 0; i < info_.paramCount; ++i) values_[i] = values[i];
    return kResultOk;
}

tresult PLUGIN_API Effect::getParameterInfo(int32 index, Vst::ParameterInfo& out) {
    if (index < 0 || index >= info_.paramCount) return kInvalidArgument;
    const ParamSpec& spec = info_.params[index];
    out = {};
    out.id = static_cast<Vst::ParamID>(index);
    copyText(out.title, spec.title);
    copyText(out.shortTitle, spec.title);
    copyText(out.units, spec.unit);
    out.stepCount = spec.steps;
    out.defaultNormalizedValue = spec.initial;
    out.flags = Vst::ParameterInfo::kCanAutomate | (spec.bypass ? Vst::ParameterInfo::kIsBypass : 0);
    return kResultOk;
}

tresult PLUGIN_API Effect::getParamStringByValue(Vst::ParamID id, Vst::ParamValue value, Vst::String128 text) {
    if (!valid(id)) return kInvalidArgument;
    const ParamSpec& spec = info_.params[id];
    char number[32];
    if (spec.steps == 1)
        std::snprintf(number, sizeof(number), "%s", value >= 0.5 ? "On" : "Off");
    else
        std::snprintf(number, sizeof(number), "%.*f", spec.digits, spec.plain(clamp01(value)));
    int i = 0;
    for (; number[i]; ++i) text[i] = static_cast<Vst::TChar>(number[i]);
    text[i] = 0;
    return kResultOk;
}

tresult PLUGIN_API Effect::getParamValueByString(Vst::ParamID id, Vst::TChar* text, Vst::ParamValue& value) {
    if (!valid(id) || !text) return kInvalidArgument;
    char number[32] = {};
    for (int i = 0; i < 31 && text[i]; ++i) number[i] = static_cast<char>(text[i]);
    char* end = nullptr;
    const double plain = std::strtod(number, &end);
    if (end == number || !std::isfinite(plain)) return kResultFalse;
    value = clamp01(info_.params[id].normalized(plain));
    return kResultOk;
}

Vst::ParamValue PLUGIN_API Effect::normalizedParamToPlain(Vst::ParamID id, Vst::ParamValue value) {
    return valid(id) ? info_.params[id].plain(clamp01(value)) : value;
}
Vst::ParamValue PLUGIN_API Effect::plainParamToNormalized(Vst::ParamID id, Vst::ParamValue plain) {
    return valid(id) ? clamp01(info_.params[id].normalized(plain)) : plain;
}
Vst::ParamValue PLUGIN_API Effect::getParamNormalized(Vst::ParamID id) { return valid(id) ? values_[id].load() : 0.0; }
tresult PLUGIN_API Effect::setParamNormalized(Vst::ParamID id, Vst::ParamValue value) {
    if (!valid(id)) return kInvalidArgument;
    values_[id] = clamp01(value);
    return kResultOk;
}

tresult PLUGIN_API Effect::setComponentHandler(Vst::IComponentHandler* handler) {
    if (handler) handler->addRef();
    if (handler_) handler_->release();
    handler_ = handler;
    return kResultOk;
}

void Effect::beginEdit(int id) {
    if (handler_) handler_->beginEdit(static_cast<Vst::ParamID>(id));
}
void Effect::performEdit(int id, double normalized) {
    values_[id] = clamp01(normalized);
    if (handler_) handler_->performEdit(static_cast<Vst::ParamID>(id), values_[id]);
}
void Effect::endEdit(int id) {
    if (handler_) handler_->endEdit(static_cast<Vst::ParamID>(id));
}

IPlugView* PLUGIN_API Effect::createView(FIDString name) {
    if (!info_.makeView || !name || std::strcmp(name, Vst::ViewType::kEditor) != 0) return nullptr;
    return info_.makeView(*this);
}

}  // namespace dropa::fx
