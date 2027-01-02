// DropaOneknobComp.vst3 の中身の指定
#include "OneknobLayout.h"
#include "OneknobPanel.h"
#include "OneknobParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) {
    return makeEditor(effect, oneknob::makePanel(effect), oneknob::kViewWidth, oneknob::kViewHeight);
}

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0xA7D31F64, 0x0C8E4B92, 0x95E2417A, 0x3F6BD8C1), "Dropa Oneknob Comp",
                                 oneknob::params(), oneknob::kCount, oneknob::makeDsp, makeView, "Fx|Dynamics"};
    return info;
}

}  // namespace dropa::fx
