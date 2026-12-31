// DropaLimiter.vst3 の中身の指定
#include "LimiterPanel.h"
#include "LimiterParams.h"

namespace dropa::fx {
namespace {

IPlugView* makeView(Effect& effect) { return makeEditor(effect, limiter::makePanel(effect), 760, 460); }

}  // namespace

const EffectInfo& effectInfo() {
    // ID は一度公開したら変えない(曲に保存される)
    static const EffectInfo info{INLINE_UID(0x6D1F3A52, 0x9C4B4E07, 0xA2D85B1C, 0x4F7E9033), "Dropa Limiter",
                                 limiter::kParams, limiter::kCount, limiter::makeDsp, makeView};
    return info;
}

}  // namespace dropa::fx
