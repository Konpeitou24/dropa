#pragma once
#include "../src/core/Player.h"

#include <vector>

// 範囲の繰り返し再生
template <class Check>
void testLoop(Check check) {
    dropa::Player player;
    player.metronome().setClickEnabled(false);
    player.setBpm(120.0);
    player.setNotes({{0.0, 0.5, 60}});
    player.setLoop(0.0, 1.0);  // 1拍 = 0.5 秒
    player.start(48000.0);
    std::vector<float> out(2 * 48000);
    player.render(out.data(), 48000, 2);
    const auto loud = [&](int from, int frames) {
        float peak = 0.0f;
        for (int i = from * 2; i < (from + frames) * 2; ++i) peak = (std::max)(peak, std::abs(out[i]));
        return peak > 0.01f;
    };
    check(loud(1000, 2000) && !loud(18000, 2000) && loud(25000, 2000) && !loud(42000, 2000), "the looped note sounds again each time round");
    check(player.metronome().position() < 1.0 + 1e-6, "the position stays inside the loop");
    player.setLoop(0.0, 0.0);
    player.render(out.data(), 48000, 2);
    check(player.metronome().position() > 1.5, "clearing the loop plays on");
}
