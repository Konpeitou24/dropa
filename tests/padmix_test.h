#pragma once
#include "../src/core/PadShape.h"
#include "../src/core/Project.h"

// パッドごとの音量と左右
template <class Check>
void testPadMix(Check check) {
    dropa::Project kit;
    const int id = kit.addInstrumentTrack().id;
    kit.setDrum(id, true);
    const auto plain = dropa::drums::padSound(kit.tracks().back(), 36);
    check(!kit.setPadMix(id, 36, {}) && kit.setPadMix(id, 36, {0.5, 1.0}), "pad mix is kept only when changed");
    const auto moved = dropa::drums::padSound(kit.tracks().back(), 36);
    const std::size_t channels = plain->channels == 2 ? 2 : 1;
    bool ok = moved->channels == 2;
    for (std::size_t i = 0; ok && i < plain->data.size() / channels; ++i) {
        ok = moved->data[i * 2] == 0.0f && moved->data[i * 2 + 1] == plain->data[i * channels + channels - 1] * 0.5f;
    }
    check(ok, "panned hard right at half volume");
    check(kit.setPadMix(id, 36, {}) && kit.tracks().back().padMix.empty(), "back to the middle forgets the mix");
}
