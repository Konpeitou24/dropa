// DropaBlend.vst3 の中身の指定
#include "BlendLayout.h"
#include "BlendPanel.h"
#include "BlendParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, blend::makePanel(effect), blend::kViewWidth, blend::kViewHeight); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0x5C2E81A7, 0x94D34B60, 0xB7F1083A, 0x6D9C24E5), "Dropa Blend",
                                 blend::params(), blend::kCount, blend::makeDsp, makeView, "Fx|Distortion"};
    return info;
}

}  // namespace dropa::fx
