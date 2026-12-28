// テスト用の VST3 音源を、本物と同じ形の部品(DLL)にする
#include "fake_vst3.h"

#ifdef _WIN32
extern "C" {
__declspec(dllexport) bool InitDll() { return true; }
__declspec(dllexport) bool ExitDll() { return true; }
__declspec(dllexport) Steinberg::IPluginFactory* PLUGIN_API GetPluginFactory() {
    static fake::Factory factory;
    return &factory;
}
}
#endif
