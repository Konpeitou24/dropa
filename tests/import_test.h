#pragma once
// 曲のファイルを分けて受け取り、音声のトラックに置く
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "../src/core/Base64.h"

#include "chord_test.h"
#include "tempo_test.h"

template <class Model, class View, class Check>
void testImportAudio(Model& viewModel, View& view, const Check& check) {
    testTempo(check);
    testChords(check);
    const std::size_t count = view.state["tracks"].size();
    const auto send = [&](int track, int offset) {  // 0.5 が2個ずつ、全部で4個
        viewModel.handle(nlohmann::json{{"type", "importAudio"}, {"track", track}, {"beat", 8.0}, {"name", "song"},
                                        {"rate", 48000}, {"channels", 1}, {"total", 4}, {"offset", offset},
                                        {"pcm", "AAAAPwAAAD8="}}.dump());
    };
    send(0, 0);
    check(view.state["tracks"].size() == count, "waits for the whole song");
    send(0, 2);
    const auto added = view.state["tracks"].back();
    check(view.state["tracks"].size() == count + 1 && added["name"] == "song" && added["clips"].size() == 1 &&
              added["clips"][0][0] == 8.0, "a dropped song becomes an audio track");
    const int id = added["id"];
    send(id, 0), send(id, 2);  // 同じ所は埋まっているので、新しいトラックへ
    check(view.state["tracks"].size() == count + 2, "a song does not overwrite audio");
    send(0, 2);  // 頭が無い分は捨てる
    check(view.state["tracks"].size() == count + 2, "a broken transfer is dropped");
    viewModel.handle(R"({"type":"undo"})"), viewModel.handle(R"({"type":"undo"})");  // 後のテストの曲は変えない
    check(view.state["tracks"].size() == count, "undo takes the songs away");

    // 120 BPM のクリックの曲を 8 拍目の少し後ろに置いて、曲の速さに合わせる
    std::vector<float> click(48000 * 10, 0.0f);
    for (std::size_t second = 0; second < 10; ++second)
        for (std::size_t half = 0; half < 2; ++half)
            for (std::size_t i = 0; i < 400; ++i) click[second * 48000 + half * 24000 + i] = i % 16 < 8 ? 0.8f : -0.8f;
    viewModel.handle(nlohmann::json{{"type", "importAudio"}, {"track", 0}, {"beat", 8.3}, {"name", "click"},
                                    {"rate", 48000}, {"channels", 1}, {"total", click.size()}, {"offset", 0},
                                    {"pcm", dropa::encodeBase64(reinterpret_cast<const unsigned char*>(click.data()), click.size() * sizeof(float))}}.dump());
    const auto track = view.state["tracks"].back();
    const double before = view.state["bpm"];
    viewModel.handle(R"({"type":"setBpm","bpm":97})");
    viewModel.handle(nlohmann::json{{"type", "syncTempo"}, {"id", track["id"]}}.dump());
    const double start = view.state["tracks"].back()["clips"][0][0];
    check(view.state["bpm"] == 120.0 && std::abs(start - 8.0) < 0.04, "the project follows the song and the beat lands on the line");
    viewModel.handle(R"({"type":"undo"})");
    check(view.state["bpm"] == 97.0, "one undo takes the tempo back");
    viewModel.handle(R"({"type":"undo"})"), viewModel.handle(R"({"type":"undo"})");
    check(view.state["tracks"].size() == count && view.state["bpm"] == before, "back to how it was");
}
