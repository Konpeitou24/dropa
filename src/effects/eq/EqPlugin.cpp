// DropaEq.vst3 の中身の指定
#include "EqPanel.h"
#include "EqParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, eq::makePanel(effect), 860, 520); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0x2B7C9E14, 0x5A0D4F63, 0x8E31C7A9, 0xD40F6B25), "Dropa EQ",
                                 eq::params(), eq::kCount, eq::makeDsp, makeView, "Fx|EQ"};
    return info;
}

}  // namespace dropa::fx
