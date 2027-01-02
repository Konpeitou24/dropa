#pragma once
#include <windows.h>

#include <functional>
#include <memory>
#include <string>

#include "../plugin/Vst3Instrument.h"

namespace dropa::platform {

// 音源の画面を出す窓。閉じたら closed を呼ぶ
class PluginEditor : private Steinberg::IPlugFrame {
public:
    // 画面が無い音源なら nullptr
    static std::unique_ptr<PluginEditor> open(HWND owner, std::shared_ptr<vst3::Instrument> instrument,
                                              const std::string& title, std::function<void()> closed);
    ~PluginEditor();
    PluginEditor(const PluginEditor&) = delete;
    PluginEditor& operator=(const PluginEditor&) = delete;

    // 音源の画面の中で押されたスペース。再生・停止は本体のものなので、呼んだ側が受け取り、音源へは渡さない。
    // Windows の文字入力欄の中では、文字として通す
    static bool isPlayKey(const MSG& message);

    bool isOpen() const { return window_ != nullptr; }
    bool shows(const IInstrument& instrument) const { return instrument_.get() == &instrument; }
    void raise();

private:
    PluginEditor() = default;
    void close();
    void fit(const Steinberg::ViewRect& size);  // 中身がこの大きさになる窓にする
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** object) override;
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* size) override;

    std::shared_ptr<vst3::Instrument> instrument_;
    Steinberg::IPlugView* view_ = nullptr;
    HWND window_ = nullptr;
    bool fitting_ = false;
    std::function<void()> closed_;
};

}  // namespace dropa::platform
