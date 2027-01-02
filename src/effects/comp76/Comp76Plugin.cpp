// Dropa76Comp.vst3 の中身の指定
#include "Comp76Panel.h"
#include "Comp76Params.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, comp76::makePanel(effect), 710, 290); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0x91D4C7A2, 0x3B6E4F15, 0x8A0C5D73, 0xE2F91B46), "Dropa 76 Comp",
                                 comp76::params(), comp76::kCount, comp76::makeDsp, makeView, "Fx|Dynamics"};
    return info;
}

}  // namespace dropa::fx
