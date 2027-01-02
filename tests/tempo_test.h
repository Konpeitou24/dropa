#pragma once
// 一定の速さで鳴るクリックから、BPM と最初の拍を当てる
#include <cmath>

#include "../src/core/TempoFinder.h"

template <class Check>
void testTempo(const Check& check) {
    for (const double bpm : {90.0, 128.0, 174.0}) {
        dropa::Sample song{"t", "t", 48000, 2, std::vector<float>(48000 * 2 * 30, 0.0f)};
        for (double second = 0.25; second < 29.9; second += 60.0 / bpm) {
            const auto first = static_cast<std::size_t>(second * 48000);
            for (std::size_t i = 0; i < 1200; ++i)
                song.data[(first + i) * 2] = song.data[(first + i) * 2 + 1] = static_cast<float>(std::sin(i * 0.4) * std::exp(-(i / 200.0)));
        }
        const auto found = dropa::findTempo(song);
        check(found && std::abs(found->bpm - bpm) < 0.2, "finds the tempo");
        check(found && std::abs(std::remainder(found->firstBeat - 0.25, 60.0 / bpm)) < 0.015, "finds where the beat falls");
    }
    check(!dropa::findTempo({"s", "s", 48000, 1, std::vector<float>(48000 * 10, 0.0f)}), "silence has no tempo");
}
