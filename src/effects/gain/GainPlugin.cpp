// DropaGain.vst3 の中身の指定
#include "GainPanel.h"
#include "GainParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, gain::makePanel(effect), gain::kViewWidth, gain::kViewHeight); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される。本体の core/Effect.h にも同じ値)
    static const EffectInfo info{INLINE_UID(0x3B7C9E21, 0x58D44A6F, 0x9E12C4A7, 0x21F5B08D), "Dropa Gain",
                                 gain::kParams, gain::kCount, gain::makeDsp, makeView};
    return info;
}

}  // namespace dropa::fx
