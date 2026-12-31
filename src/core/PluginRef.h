#pragma once
#include <memory>
#include <string>

namespace dropa {

// 使う VST3 の指定と、その中で設定した状態
struct PluginRef {
    std::string path;     // .vst3 の場所(UTF-8)
    std::string classId;  // 中の部品の ID(16進)
    std::string name;
    std::shared_ptr<const std::string> component, controller;
    bool effect = false;  // 音源ではなくエフェクトとして読み込む
};

}  // namespace dropa
