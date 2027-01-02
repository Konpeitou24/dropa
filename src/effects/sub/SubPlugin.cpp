// DropaSub.vst3 の中身の指定
#include "SubPanel.h"
#include "SubParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, sub::makePanel(effect), 480, 390); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0x6A1F3D92, 0xC47B4E08, 0xA5D2196C, 0x3E80B7F4), "Dropa Sub",
                                 sub::params(), sub::kCount, sub::makeDsp, makeView, "Fx|Pitch Shift"};
    return info;
}

}  // namespace dropa::fx
