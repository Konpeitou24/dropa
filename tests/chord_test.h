#pragma once
// 倍音と太鼓のような雑音が混ざった曲から、和音を当てる
#include <cmath>

#include "../src/core/ChordFinder.h"

template <class Check>
void testChords(const Check& check) {
    const int rate = 48000;
    const int chords[4][4] = {{36, 60, 64, 67}, {45, 57, 60, 64}, {41, 57, 60, 65}, {43, 59, 62, 67}};  // C Am F G。先頭はベース
    const int masks[4] = {0x091, 0x211, 0x221, 0x884}, basses[4] = {0, 9, 5, 7};
    dropa::Sample song{"c", "c", rate, 1, std::vector<float>(rate * 32, 0.0f)};
    unsigned noise = 1;
    for (std::size_t i = 0; i < song.data.size(); ++i) {
        const double t = static_cast<double>(i) / rate;
        const int* chord = chords[static_cast<int>(t / 2.0) % 4];  // 120 BPM で1小節ずつ
        for (int n = 0; n < 4; ++n)
            for (int h = 1; h <= 6; ++h)
                song.data[i] += static_cast<float>(0.05 / h * std::sin(2 * 3.14159265358979 * h * t * 443.0 * std::pow(2.0, (chord[n] - 69) / 12.0)));
        noise = noise * 1103515245u + 12345u;
        song.data[i] += static_cast<float>((noise >> 16 & 0x7FFF) / 32768.0 - 0.5) * static_cast<float>(0.4 * std::exp(-std::fmod(t, 0.5) * 30));
    }
    const auto found = dropa::chordsPerBeat(dropa::analyzeNotes(song), 4.0, 120.0);
    int right = 0;
    for (const auto& c : found) {
        const int bar = (c.beat - 4) / 4 % 4;
        right += c.beat >= 4 && c.beat < 68 && c.mask == masks[bar] && c.bass == basses[bar];
    }
    check(right >= 58, "reads the chords of a song, beat by beat");
    const auto keys = dropa::findKey(dropa::analyzeNotes(song));
    check(keys.size() == 2 && keys[0].major == 0, "reads the key of a song");
    check(dropa::findKey(dropa::analyzeNotes({"s", "s", rate, 1, std::vector<float>(rate * 10, 0.0f)})).empty(), "silence has no key");
    check(dropa::chordsPerBeat(dropa::analyzeNotes({"s", "s", rate, 1, std::vector<float>(rate * 10, 0.0f)}), 0.0, 120.0).empty(), "silence has no chord");
}
