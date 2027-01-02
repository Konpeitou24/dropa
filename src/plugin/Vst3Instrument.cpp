#include "Vst3Instrument.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _MSC_VER
#include <excpt.h>
#endif

using namespace Steinberg;

namespace dropa::vst3 {
namespace {

constexpr float kQuiet = 1.0e-5f;

std::string hex(const TUID id) {
    static const char* digits = "0123456789ABCDEF";
    std::string out;
    for (int i = 0; i < 16; ++i) {
        const unsigned char byte = static_cast<unsigned char>(id[i]);
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
    return out;
}

bool fromHex(const std::string& text, TUID id) {
    if (text.size() != 32) return false;
    for (int i = 0; i < 16; ++i) {
        unsigned value = 0;
        if (std::sscanf(text.c_str() + i * 2, "%2x", &value) != 1) return false;
        id[i] = static_cast<char>(value);
    }
    return true;
}

std::string bounded(const char* text, std::size_t size) {
    std::size_t n = 0;
    while (n < size && text[n]) ++n;
    return std::string(text, n);
}

// 音源の中で落ちても、本体は落とさない(MSVC だけ)。false なら落ちた
bool guardedProcess(Vst::IAudioProcessor* processor, Vst::ProcessData& data) noexcept {
#ifdef _MSC_VER
    __try {
        processor->process(data);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    processor->process(data);
    return true;
#endif
}

}  // namespace

std::vector<ClassEntry> listClasses(IPluginFactory& factory) {
    std::vector<ClassEntry> list;
    IPluginFactory2* two = nullptr;
    factory.queryInterface(IPluginFactory2::iid, reinterpret_cast<void**>(&two));
    PFactoryInfo maker{};
    factory.getFactoryInfo(&maker);
    for (int32 i = 0; i < factory.countClasses(); ++i) {
        PClassInfo info{};
        if (factory.getClassInfo(i, &info) != kResultOk) continue;
        if (bounded(info.category, sizeof(info.category)) != kVstAudioEffectClass) continue;
        ClassEntry entry{hex(info.cid), bounded(info.name, sizeof(info.name)),
                         bounded(maker.vendor, sizeof(maker.vendor)), {}, false};
        PClassInfo2 more{};
        if (two && two->getClassInfo2(i, &more) == kResultOk) {
            entry.categories = bounded(more.subCategories, sizeof(more.subCategories));
            entry.instrument = entry.categories.find("Instrument") != std::string::npos;
            if (const std::string vendor = bounded(more.vendor, sizeof(more.vendor)); !vendor.empty()) entry.vendor = vendor;
        }
        list.push_back(std::move(entry));
    }
    if (two) two->release();
    return list;
}

std::shared_ptr<Instrument> Instrument::create(IPluginFactory& factory, const std::string& classId,
                                               std::shared_ptr<void> module, bool effect) {
    TUID id{};
    if (!fromHex(classId, id)) return nullptr;
    std::shared_ptr<Instrument> instrument(new Instrument);
    instrument->module_ = std::move(module);
    instrument->effect_ = effect;
    if (!instrument->setup(factory, id)) return nullptr;
    return instrument;
}

bool Instrument::setup(IPluginFactory& factory, const TUID classId) {
    if (factory.createInstance(classId, Vst::IComponent::iid, reinterpret_cast<void**>(&component_)) != kResultOk || !component_) {
        return false;
    }
    if (component_->initialize(&host_) != kResultOk) return false;
    if (component_->queryInterface(Vst::IAudioProcessor::iid, reinterpret_cast<void**>(&processor_)) != kResultOk || !processor_) {
        return false;
    }
    if (processor_->canProcessSampleSize(Vst::kSample32) != kResultOk) return false;

    // 操作側(画面とつまみ): 同じ部品のことも、別のこともある
    if (component_->queryInterface(Vst::IEditController::iid, reinterpret_cast<void**>(&controller_)) != kResultOk) {
        controller_ = nullptr;
        TUID other{};
        if (component_->getControllerClassId(other) == kResultOk &&
            factory.createInstance(other, Vst::IEditController::iid, reinterpret_cast<void**>(&controller_)) == kResultOk &&
            controller_) {
            separate_ = true;
            if (controller_->initialize(&host_) != kResultOk) return false;
        }
    }
    if (controller_) {
        controller_->setComponentHandler(this);
        Vst::IConnectionPoint *a = nullptr, *b = nullptr;
        component_->queryInterface(Vst::IConnectionPoint::iid, reinterpret_cast<void**>(&a));
        controller_->queryInterface(Vst::IConnectionPoint::iid, reinterpret_cast<void**>(&b));
        if (separate_ && a && b) {
            a->connect(b);
            b->connect(a);
        }
        if (a) a->release();
        if (b) b->release();
        MemoryStream now;
        if (component_->getState(&now) == kResultOk) {
            now.rewind();
            controller_->setComponentState(&now);
        }
        Vst::IMidiMapping* midi = nullptr;
        if (controller_->queryInterface(Vst::IMidiMapping::iid, reinterpret_cast<void**>(&midi)) == kResultOk && midi) {
            Vst::ParamID id = Vst::kNoParamId;
            if (midi->getMidiControllerAssignment(0, 0, Vst::kCtrlSustainOnOff, id) == kResultOk) pedal_ = id;
            midi->release();
        }
    }
    if (component_->getBusCount(Vst::kEvent, Vst::kInput) > 0) {
        component_->activateBus(Vst::kEvent, Vst::kInput, 0, true);
    } else if (!effect_) {
        return false;  // ノートを受けない物は音源にできない
    }
    if (effect_ && component_->getBusCount(Vst::kAudio, Vst::kInput) < 1) return false;

    // 音の出口: 全部のバスに場所を用意して、最初の1つを聞く
    for (const Vst::BusDirection direction : {Vst::kInput, Vst::kOutput}) {
        auto& buses = direction == Vst::kInput ? inputs_ : outputs_;
        const int32 count = component_->getBusCount(Vst::kAudio, direction);
        if (count < 0 || count > 64) return false;
        for (int32 i = 0; i < count; ++i) {
            Vst::BusInfo info{};
            component_->getBusInfo(Vst::kAudio, direction, i, info);
            const int32 channels = info.channelCount < 0 || info.channelCount > 32 ? 0 : info.channelCount;
            Vst::AudioBusBuffers bus{};
            bus.numChannels = channels;
            buses.push_back(bus);
            pointers_.emplace_back(channels, nullptr);
            const bool main = i == 0 && (direction == Vst::kOutput || effect_);
            component_->activateBus(Vst::kAudio, direction, i, main);
            if (main && direction == Vst::kOutput && channels > 0) mainOutput_ = 0;
        }
    }
    return mainOutput_ == 0;
}

Instrument::~Instrument() {
    activate(false);
    if (controller_) controller_->setComponentHandler(nullptr);
    if (separate_ && controller_ && component_) {
        Vst::IConnectionPoint *a = nullptr, *b = nullptr;
        component_->queryInterface(Vst::IConnectionPoint::iid, reinterpret_cast<void**>(&a));
        controller_->queryInterface(Vst::IConnectionPoint::iid, reinterpret_cast<void**>(&b));
        if (a && b) {
            a->disconnect(b);
            b->disconnect(a);
        }
        if (a) a->release();
        if (b) b->release();
        controller_->terminate();
    }
    if (controller_) controller_->release();
    if (processor_) processor_->release();
    if (component_) {
        component_->terminate();
        component_->release();
    }
}

void Instrument::activate(bool on) {
    if (active_ == on || !processor_) return;
    if (on) component_->setActive(true);
    processor_->setProcessing(on);
    if (!on) component_->setActive(false);
    active_ = on;
}

void Instrument::prepare(double sampleRate, int maxFrames) {
    std::lock_guard<std::mutex> guard(lock_);
    if (failed_ || sampleRate <= 0 || maxFrames <= 0) return;
    if (active_ && sampleRate == sampleRate_ && maxFrames == maxFrames_) return;
    activate(false);
    sampleRate_ = sampleRate;
    maxFrames_ = maxFrames;
    Vst::ProcessSetup setup{mode_, Vst::kSample32, maxFrames, sampleRate};
    processor_->setupProcessing(setup);

    buffers_.clear();
    std::size_t total = 0;
    for (const auto& bus : pointers_) total += bus.size();
    buffers_.assign(total, std::vector<float>(maxFrames, 0.0f));
    std::size_t next = 0, bus = 0;
    for (auto* list : {&inputs_, &outputs_}) {
        for (Vst::AudioBusBuffers& buffers : *list) {
            for (float*& pointer : pointers_[bus]) pointer = buffers_[next++].data();
            buffers.channelBuffers32 = pointers_[bus].data();
            ++bus;
        }
    }
    data_.processMode = mode_;
    data_.symbolicSampleSize = Vst::kSample32;
    data_.numInputs = static_cast<int32>(inputs_.size());
    data_.numOutputs = static_cast<int32>(outputs_.size());
    data_.inputs = inputs_.empty() ? nullptr : inputs_.data();
    data_.outputs = outputs_.empty() ? nullptr : outputs_.data();
    data_.inputEvents = &events_;
    data_.inputParameterChanges = &changes_;
    data_.processContext = &context_;
    context_ = {};
    context_.sampleRate = sampleRate;
    activate(true);
}

// 鳴っている音を全部切る
void Instrument::reset() {
    std::lock_guard<std::mutex> guard(lock_);
    if (failed_ || !active_) return;
    drain();  // setActive の切り替えだけでは、鳴り続ける音源がある
    activate(false);
    activate(true);
}

void Instrument::drain() {
    laterCount_ = 0;
    if (down_.none() && !pedalHeld_ && !ringing_) return;
    events_.clear();
    changes_.clear();
    if (pedalHeld_ && pedal_ != Vst::kNoParamId) change(pedal_, 0.0);
    for (int pitch = 0; pitch < 128; ++pitch) {
        if (!down_[pitch]) continue;
        Vst::Event event{};
        event.type = Vst::Event::kNoteOffEvent;
        event.noteOff.pitch = static_cast<int16>(pitch);
        event.noteOff.noteId = -1;
        events_.addEvent(event);
    }
    down_.reset();
    pedalHeld_ = ringing_ = false;
    // 余韻は 8 秒まで。0.2 秒続けて静かなら終わり
    const long long limit = static_cast<long long>(sampleRate_ * 8.0), enough = static_cast<long long>(sampleRate_ * 0.2);
    for (long long done = 0, quiet = 0; done < limit && quiet < enough && !failed_; done += maxFrames_) {
        clear(maxFrames_);
        run(maxFrames_);
        events_.clear();
        changes_.clear();
        float peak = 0.0f;
        for (int channel = 0; channel < outputs_[0].numChannels; ++channel) {
            for (int i = 0; i < maxFrames_; ++i) peak = (std::max)(peak, std::abs(outputs_[0].channelBuffers32[channel][i]));
        }
        quiet = peak < kQuiet ? quiet + maxFrames_ : 0;
    }
}

void Instrument::clear(int frames) noexcept {
    for (auto& buffer : buffers_) std::memset(buffer.data(), 0, sizeof(float) * frames);
}

void Instrument::change(Vst::ParamID id, double value) noexcept {
    int32 index = 0, point = 0;
    if (Vst::IParamValueQueue* queue = changes_.addParameterData(id, index)) queue->addPoint(0, value, point);
}

void Instrument::takeEdits() noexcept {
    events_.clear();
    changes_.clear();
    for (std::size_t at = read_; at != written_; read_ = ++at) change(edits_[at % kEdits].id, edits_[at % kEdits].value);
}

void Instrument::prepare(double sampleRate) {
    prepare(sampleRate, kEffectBlock);
    reset();  // 前の余韻を残さない
}

void Instrument::process(double bpm, float* left, float* right, int frames) noexcept {
    std::unique_lock<std::mutex> guard(lock_, std::try_to_lock);
    if (!guard.owns_lock() || failed_ || !active_ || frames > maxFrames_ || inputs_.empty()) return;  // 素通し
    tempo_ = bpm;
    takeEdits();
    clear(frames);
    Vst::AudioBusBuffers& in = inputs_[0];
    in.silenceFlags = 0;
    if (in.numChannels > 1) {
        std::memcpy(in.channelBuffers32[0], left, sizeof(float) * frames);
        std::memcpy(in.channelBuffers32[1], right, sizeof(float) * frames);
    } else if (in.numChannels == 1) {
        for (int i = 0; i < frames; ++i) in.channelBuffers32[0][i] = (left[i] + right[i]) * 0.5f;
    }
    run(frames);
    if (failed_) return;
    const Vst::AudioBusBuffers& out = outputs_[0];
    std::memcpy(left, out.channelBuffers32[0], sizeof(float) * frames);
    std::memcpy(right, out.channelBuffers32[out.numChannels > 1 ? 1 : 0], sizeof(float) * frames);
}

void Instrument::run(int frames) noexcept {
    data_.numSamples = frames;
    context_.state = Vst::ProcessContext::kPlaying | Vst::ProcessContext::kTempoValid | Vst::ProcessContext::kTimeSigValid;
    context_.tempo = tempo_;
    context_.timeSigNumerator = context_.timeSigDenominator = 4;
    for (Vst::AudioBusBuffers& bus : outputs_) bus.silenceFlags = 0;
    if (!guardedProcess(processor_, data_)) failed_ = true;
    context_.projectTimeSamples += frames;
}

void Instrument::process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept {
    std::unique_lock<std::mutex> guard(lock_, std::try_to_lock);
    if (!guard.owns_lock()) {
        for (std::size_t i = 0; i < count && laterCount_ < kHeldBack; ++i) {
            if (events[i].on && !events[i].pedal) continue;  // 遅れて鳴る音は出さない
            later_[laterCount_] = events[i];
            later_[laterCount_++].offset = 0;
        }
        return;
    }
    if (failed_ || !active_ || frames > maxFrames_) return;
    takeEdits();
    clear(frames);
    const std::size_t held = laterCount_;
    laterCount_ = 0;
    for (std::size_t i = 0; i < held + count; ++i) {
        const NoteEvent& note = i < held ? later_[i] : events[i - held];
        if (note.pedal) {
            pedalHeld_ = note.on;
            if (pedal_ != Vst::kNoParamId) change(pedal_, note.on ? 1.0 : 0.0);
            continue;
        }
        if (note.pitch >= 0 && note.pitch < 128) down_[note.pitch] = note.on;
        Vst::Event event{};
        event.sampleOffset = note.offset < 0 ? 0 : note.offset >= frames ? frames - 1 : note.offset;
        if (note.on) {
            event.type = Vst::Event::kNoteOnEvent;
            event.noteOn.pitch = static_cast<int16>(note.pitch);
            event.noteOn.velocity = note.velocity;
            event.noteOn.noteId = -1;
        } else {
            event.type = Vst::Event::kNoteOffEvent;
            event.noteOff.pitch = static_cast<int16>(note.pitch);
            event.noteOff.noteId = -1;
        }
        events_.addEvent(event);
    }
    run(frames);
    if (failed_) return;
    const Vst::AudioBusBuffers& main = outputs_[0];
    const float* l = main.channelBuffers32[0];
    const float* r = main.numChannels > 1 ? main.channelBuffers32[1] : l;
    float peak = 0.0f;
    for (int i = 0; i < frames; ++i) {
        left[i] += l[i];
        right[i] += r[i];
        peak = (std::max)(peak, (std::max)(std::abs(l[i]), std::abs(r[i])));
    }
    ringing_ = peak >= kQuiet;
}

State Instrument::state() {
    State state;
    if (failed_ || !component_) return state;
    MemoryStream component;
    if (component_->getState(&component) == kResultOk) state.component = component.bytes();
    MemoryStream controller;
    if (controller_ && controller_->getState(&controller) == kResultOk) state.controller = controller.bytes();
    return state;
}

void Instrument::setState(const State& state) {
    std::lock_guard<std::mutex> guard(lock_);
    if (failed_ || !component_ || state.component.empty()) return;
    MemoryStream component(state.component);
    component_->setState(&component);
    if (!controller_) return;
    component.rewind();
    controller_->setComponentState(&component);
    if (!state.controller.empty()) {
        MemoryStream controller(state.controller);
        controller_->setState(&controller);
    }
}

IPlugView* Instrument::createView() {
    return failed_ || !controller_ ? nullptr : controller_->createView(Vst::ViewType::kEditor);
}

tresult PLUGIN_API Instrument::performEdit(Vst::ParamID id, Vst::ParamValue value) {
    const std::size_t at = written_;
    if (at - read_ < kEdits) {
        edits_[at % kEdits] = {id, value};
        written_ = at + 1;
    }
    return kResultOk;
}

tresult PLUGIN_API Instrument::endEdit(Vst::ParamID) {
    if (edited_) edited_();
    return kResultOk;
}

}  // namespace dropa::vst3
