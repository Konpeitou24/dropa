#pragma once
#include "../src/core/Player.h"

#include <memory>
#include <set>
#include <vector>

// 押さえられている鍵を覚えるだけの音源
struct HeldKeys : dropa::IInstrument {
    std::set<int> down;
    void prepare(double, int) override {}
    void reset() override {}  // 鳴りっぱなしを消してくれない音源もある
    void process(const dropa::NoteEvent* events, std::size_t count, float*, float*, int) noexcept override {
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pedal) continue;
            if (events[i].on) down.insert(events[i].pitch);
            else down.erase(events[i].pitch);
        }
    }
};

// 試し聞きや再生の途中で音源を持ち替えても、鳴りっぱなしにしない
template <class Check>
void testHandOver(Check check) {
    const auto keys = std::make_shared<HeldKeys>();
    float left[64], right[64];
    double positions[64]{};
    dropa::TrackRenderer renderer(1);
    std::shared_ptr<dropa::IInstrument> held = keys, none;
    renderer.swapInstrument(held);
    renderer.start(48000.0);
    renderer.audition({0.0, 0.0, 60, 1}, 1.0);
    renderer.render(positions, 64, left, right);
    check(keys->down.count(60) == 1, "an audition presses the key");
    renderer.swapInstrument(none);
    check(keys->down.empty(), "taking the instrument away lets the key go");
}

// 範囲の繰り返し再生
template <class Check>
void testLoop(Check check) {
    testHandOver(check);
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
