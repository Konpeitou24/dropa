#pragma once
// オートメーショントラックと出力先
#include "../src/core/Schedule.h"

template <class FakeView, class FakeSaver, class FakeAudio, class Check>
void testAutomation(const std::filesystem::path& folder, Check check) {
    const std::vector<dropa::AutoPoint> line{{4.0, 1.0}, {8.0, 0.0}};
    check(dropa::automationGain({}, 3.0) == 1.0f, "automation: no points keep the volume");
    check(dropa::automationGain(line, 0.0) == 1.0f && dropa::automationGain(line, 20.0) == 0.0f, "automation: ends are held");
    check(std::abs(dropa::automationGain(line, 6.0) - 0.25f) < 1e-6f, "automation: straight on the fader scale");

    std::filesystem::create_directories(folder);
    dropa::ProjectStore store(folder / "work");
    FakeView view;
    FakeSaver saver;
    FakeAudio audio;
    dropa::MainViewModel model(store, view, saver, audio, {}, folder);
    model.handle(R"({"type":"create","name":"automation","bpm":120})");
    while (view.state["tracks"].size() < 2) model.handle(R"({"type":"addTrack"})");
    const int lead = view.state["tracks"][0]["id"], curve = view.state["tracks"][1]["id"];
    const auto send = [&model](const nlohmann::json& request) { model.handle(request.dump()); };
    send({{"type", "setOutput"}, {"id", lead}, {"target", curve}});
    check(view.state["tracks"][0]["output"] == 0, "automation: only an automation track can be an output");
    send({{"type", "setAutomationTrack"}, {"id", curve}});
    send({{"type", "setOutput"}, {"id", lead}, {"target", curve}});
    send({{"type", "setOutput"}, {"id", curve}, {"target", curve}});
    send({{"type", "setAutomation"}, {"id", curve}, {"points", {{8, 0.0}, {4, 5.0}, {-1, 1.0}}}});
    check(view.state["tracks"][0]["output"] == curve && view.state["tracks"][1]["output"] == 0, "automation: output is switched");
    check(view.state["tracks"][1]["points"] == nlohmann::json({{4.0, 2.0}, {8.0, 0.0}}), "automation: points are sorted and limited");
    model.handle(R"({"type":"undo"})");
    check(view.state["tracks"][1]["points"].empty(), "automation: points can be undone");
    model.handle(R"({"type":"redo"})");
    model.handle(R"({"type":"save"})");
    const auto file = store.currentFile();
    const auto again = store.open(file);
    check(again && again->tracks().size() == 2 && again->tracks()[1].automation && again->tracks()[1].points.size() == 2 &&
              again->tracks()[0].output == curve,
          "automation: kept in the file");
    if (again) {
        const dropa::Mix mix = dropa::mixdown(*again);
        check(mix.channels[0].points.size() == 2 && mix.channels[1].points.empty(), "automation: only routed tracks move");
    }
    send({{"type", "setBass808"}, {"id", curve}, {"bass808", false}});
    check(view.state["tracks"][0]["output"] == 0 && view.state["tracks"][1]["points"].empty(), "automation: back to an instrument returns to master");
    send({{"type", "setAutomationTrack"}, {"id", curve}});
    send({{"type", "setOutput"}, {"id", lead}, {"target", curve}});
    send({{"type", "removeTrack"}, {"id", curve}});
    check(view.state["tracks"][0]["output"] == 0, "automation: removing it returns to master");
}
