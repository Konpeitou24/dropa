#pragma once
// 曲のファイルを分けて受け取り、音声のトラックに置く
#include <nlohmann/json.hpp>
#include <string>

template <class Model, class View, class Check>
void testImportAudio(Model& viewModel, View& view, const Check& check) {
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
}
