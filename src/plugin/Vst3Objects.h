#pragma once
// VST3 の音源に、こちら側から渡す部品(状態の入れ物・伝言・鳴らす合図・つまみの変化)。OS に依存しない
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

namespace dropa::vst3 {

using namespace Steinberg;

// queryInterface と数え方。heap なら、誰も持たなくなった時に消える
template <class Interface, bool heap = false>
class Object : public Interface {
public:
    virtual ~Object() = default;
    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override {
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, Interface::iid)) {
            addRef();
            *object = static_cast<Interface*>(this);
            return kResultOk;
        }
        *object = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++count_; }
    uint32 PLUGIN_API release() override {
        const uint32 left = --count_;
        if (heap && left == 0) delete this;
        return left;
    }

private:
    std::atomic<uint32> count_{1};
};

// 状態の読み書きに使う、メモリ上のストリーム
class MemoryStream : public Object<IBStream> {
public:
    MemoryStream() = default;
    explicit MemoryStream(std::string bytes) : bytes_(std::move(bytes)) {}
    const std::string& bytes() const { return bytes_; }
    void rewind() { at_ = 0; }

    tresult PLUGIN_API read(void* buffer, int32 size, int32* done) override {
        const std::size_t n = size < 0 || at_ >= bytes_.size() ? 0 : (std::min)(static_cast<std::size_t>(size), bytes_.size() - at_);
        std::memcpy(buffer, bytes_.data() + at_, n);
        at_ += n;
        if (done) *done = static_cast<int32>(n);
        return kResultOk;
    }
    tresult PLUGIN_API write(void* buffer, int32 size, int32* done) override {
        if (size < 0 || at_ + static_cast<std::size_t>(size) > kMaxBytes) return kResultFalse;
        if (at_ + size > bytes_.size()) bytes_.resize(at_ + size);
        std::memcpy(&bytes_[at_], buffer, size);
        at_ += size;
        if (done) *done = size;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64 position, int32 mode, int64* result) override {
        const int64 base = mode == kIBSeekCur ? static_cast<int64>(at_) : mode == kIBSeekEnd ? static_cast<int64>(bytes_.size()) : 0;
        if (base + position < 0 || base + position > static_cast<int64>(kMaxBytes)) return kInvalidArgument;
        at_ = static_cast<std::size_t>(base + position);
        if (result) *result = static_cast<int64>(at_);
        return kResultOk;
    }
    tresult PLUGIN_API tell(int64* position) override {
        if (position) *position = static_cast<int64>(at_);
        return kResultOk;
    }

private:
    static constexpr std::size_t kMaxBytes = 256u * 1024 * 1024;
    std::string bytes_;
    std::size_t at_ = 0;
};

// 音源の処理側と操作側がやり取りする伝言の中身
class Attributes : public Object<Vst::IAttributeList, true> {
public:
    tresult PLUGIN_API setInt(AttrID id, int64 value) override { numbers_[id] = value; return kResultOk; }
    tresult PLUGIN_API getInt(AttrID id, int64& value) override { return get(numbers_, id, value); }
    tresult PLUGIN_API setFloat(AttrID id, double value) override { floats_[id] = value; return kResultOk; }
    tresult PLUGIN_API getFloat(AttrID id, double& value) override { return get(floats_, id, value); }
    tresult PLUGIN_API setString(AttrID id, const Vst::TChar* text) override {
        std::u16string& out = strings_[id];
        out.clear();
        for (; text && *text; ++text) out.push_back(static_cast<char16_t>(*text));
        return kResultOk;
    }
    tresult PLUGIN_API getString(AttrID id, Vst::TChar* text, uint32 bytes) override {
        const auto found = strings_.find(id);
        const std::size_t room = bytes / sizeof(Vst::TChar);
        if (found == strings_.end() || room == 0) return kResultFalse;
        const std::size_t n = (std::min)(found->second.size(), room - 1);
        for (std::size_t i = 0; i < n; ++i) text[i] = static_cast<Vst::TChar>(found->second[i]);
        text[n] = 0;
        return kResultOk;
    }
    tresult PLUGIN_API setBinary(AttrID id, const void* data, uint32 bytes) override {
        const char* first = static_cast<const char*>(data);
        binaries_[id].assign(first, first + bytes);
        return kResultOk;
    }
    tresult PLUGIN_API getBinary(AttrID id, const void*& data, uint32& bytes) override {
        const auto found = binaries_.find(id);
        if (found == binaries_.end()) return kResultFalse;
        data = found->second.data();
        bytes = static_cast<uint32>(found->second.size());
        return kResultOk;
    }

private:
    template <class T>
    static tresult get(const std::map<std::string, T>& from, AttrID id, T& value) {
        const auto found = from.find(id);
        if (found == from.end()) return kResultFalse;
        value = found->second;
        return kResultOk;
    }
    std::map<std::string, int64> numbers_;
    std::map<std::string, double> floats_;
    std::map<std::string, std::u16string> strings_;
    std::map<std::string, std::vector<char>> binaries_;
};

class Message : public Object<Vst::IMessage, true> {
public:
    ~Message() override { attributes_->release(); }
    FIDString PLUGIN_API getMessageID() override { return id_.c_str(); }
    void PLUGIN_API setMessageID(FIDString id) override { id_ = id ? id : ""; }
    Vst::IAttributeList* PLUGIN_API getAttributes() override { return attributes_; }

private:
    std::string id_;
    Attributes* attributes_ = new Attributes;
};

class HostApplication : public Object<Vst::IHostApplication> {
public:
    tresult PLUGIN_API getName(Vst::String128 name) override {
        const char* text = "Dropa";
        for (int i = 0; i < 6; ++i) name[i] = static_cast<Vst::TChar>(text[i]);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID cid, TUID, void** object) override {
        if (FUnknownPrivate::iidEqual(cid, Vst::IMessage::iid)) *object = static_cast<Vst::IMessage*>(new Message);
        else if (FUnknownPrivate::iidEqual(cid, Vst::IAttributeList::iid)) *object = static_cast<Vst::IAttributeList*>(new Attributes);
        else {
            *object = nullptr;
            return kResultFalse;
        }
        return kResultOk;
    }
};

// 1まとまり分のノートの合図。音声スレッドで使うので、確保しない
class Events : public Object<Vst::IEventList> {
public:
    void clear() { count_ = 0; }
    int32 PLUGIN_API getEventCount() override { return count_; }
    tresult PLUGIN_API getEvent(int32 index, Vst::Event& event) override {
        if (index < 0 || index >= count_) return kInvalidArgument;
        event = list_[index];
        return kResultOk;
    }
    tresult PLUGIN_API addEvent(Vst::Event& event) override {
        if (count_ >= static_cast<int32>(list_.size())) return kResultFalse;
        list_[count_++] = event;
        return kResultOk;
    }

private:
    std::array<Vst::Event, 512> list_{};
    int32 count_ = 0;
};

// つまみ1つ分の変化。ここでは、まとまりの先頭の値を1つだけ持つ
class ParameterQueue : public Object<Vst::IParamValueQueue> {
public:
    void set(Vst::ParamID id, Vst::ParamValue value) { id_ = id; value_ = value; offset_ = 0; }
    Vst::ParamID PLUGIN_API getParameterId() override { return id_; }
    int32 PLUGIN_API getPointCount() override { return 1; }
    tresult PLUGIN_API getPoint(int32 index, int32& offset, Vst::ParamValue& value) override {
        if (index != 0) return kInvalidArgument;
        offset = offset_;
        value = value_;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32 offset, Vst::ParamValue value, int32& index) override {
        offset_ = offset;
        value_ = value;
        index = 0;
        return kResultOk;
    }

private:
    Vst::ParamID id_ = 0;
    Vst::ParamValue value_ = 0.0;
    int32 offset_ = 0;
};

// 1まとまり分のつまみの変化(画面で回した分を処理側へ)。確保しない
class ParameterChanges : public Object<Vst::IParameterChanges> {
public:
    void clear() { count_ = 0; }
    int32 PLUGIN_API getParameterCount() override { return count_; }
    Vst::IParamValueQueue* PLUGIN_API getParameterData(int32 index) override {
        return index >= 0 && index < count_ ? &queues_[index] : nullptr;
    }
    Vst::IParamValueQueue* PLUGIN_API addParameterData(const Vst::ParamID& id, int32& index) override {
        for (int32 i = 0; i < count_; ++i) {
            if (queues_[i].getParameterId() == id) {
                index = i;
                return &queues_[i];
            }
        }
        if (count_ >= static_cast<int32>(queues_.size())) return nullptr;
        queues_[count_].set(id, 0.0);
        index = count_;
        return &queues_[count_++];
    }

private:
    std::array<ParameterQueue, 128> queues_;
    int32 count_ = 0;
};

}  // namespace dropa::vst3
