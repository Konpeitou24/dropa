// プラグインの入口。中身は effectInfo() が決める
#include <cstring>

#include "Effect.h"
#include "pluginterfaces/base/ipluginbase.h"

namespace dropa::fx {
namespace {

class Factory : public IPluginFactory2 {
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override {
        using namespace FUnknownPrivate;
        if (iidEqual(iid, FUnknown::iid) || iidEqual(iid, IPluginFactory::iid) || iidEqual(iid, IPluginFactory2::iid)) {
            *object = static_cast<IPluginFactory2*>(this);
            return kResultOk;
        }
        *object = nullptr;
        return kNoInterface;
    }
    // 1つだけをずっと持つので、数えない
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* info) override {
        *info = PFactoryInfo("Konpeitou", "https://github.com/Konpeitou24/dropa", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 1; }
    tresult PLUGIN_API getClassInfo(int32 index, PClassInfo* info) override {
        if (index != 0) return kInvalidArgument;
        *info = PClassInfo(effectInfo().cid, PClassInfo::kManyInstances, kVstAudioEffectClass, effectInfo().name);
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 index, PClassInfo2* info) override {
        if (index != 0) return kInvalidArgument;
        *info = PClassInfo2(effectInfo().cid, PClassInfo::kManyInstances, kVstAudioEffectClass, effectInfo().name, 0,
                            effectInfo().category, nullptr, "1.0.0", "VST 3.8.1");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid, FIDString iid, void** object) override {
        *object = nullptr;
        if (std::memcmp(cid, effectInfo().cid, sizeof(TUID)) != 0) return kNoInterface;
        Effect* effect = new Effect(effectInfo());
        const tresult result = effect->queryInterface(*reinterpret_cast<const TUID*>(iid), object);
        effect->release();
        return result;
    }
};

}  // namespace
}  // namespace dropa::fx

#ifdef _WIN32
#define DROPA_EXPORT extern "C" __declspec(dllexport)
#else
#define DROPA_EXPORT extern "C"
#endif

DROPA_EXPORT Steinberg::IPluginFactory* PLUGIN_API GetPluginFactory() {
    static dropa::fx::Factory factory;
    return &factory;
}
DROPA_EXPORT bool InitDll() { return true; }
DROPA_EXPORT bool ExitDll() { return true; }
