#pragma once
#include <cmath>
#include <vector>

#include "../src/core/Effects.h"
#include "../src/core/Player.h"
#include "../src/core/ProjectStore.h"

template <class Check>
void testEffects(const Check& check) {
    using namespace dropa;
    constexpr int kRate = 8000;
    const auto peak = [](const std::vector<float>& v, int from, int to) {
        float top = 0;
        for (int i = from; i < to; ++i) top = (std::max)(top, std::abs(v[i]));
        return top;
    };
    const auto run = [&](double value) {
        auto unit = makeEffect("gain", kRate);
        std::vector<float> l{0.5f, -0.123456789f, 1.5f, 0.0f}, r(l);
        unit->process({value, 0, 0, 0}, 120.0, l.data(), r.data(), 4);
        return l;
    };
    check(run(0.5) == std::vector<float>{0.5f, -0.123456789f, 1.5f, 0.0f}, "0 dB leaves every sample as it was");
    check(std::abs(run(0.625)[0] - 0.5f * 1.99526f) < 1e-4f && std::abs(run(0.375)[0] - 0.5f * 0.501187f) < 1e-4f, "plus and minus 6 dB");
    check(run(1.0)[2] > 20.0f, "nothing is clipped on the way");
    check(!makeEffect("reverb", kRate), "unknown effects are refused");

    Project project;
    const int id = project.addInstrumentTrack().id;
    const int first = project.addEffect(id, "gain"), master = project.addEffect(0, "gain");
    const int second = project.addEffect(id, "gain");
    check(first && second && master && !project.addEffect(id, "nothing") && !project.addEffect(999, "gain"), "effects are added");
    check(project.moveEffect(id, second, 0) && project.tracks()[0].inserts[0].id == second, "and reordered");
    check(project.setEffect(id, first, false, {2.0, 0.5, 0.5, 0.0}) && project.tracks()[0].inserts[1].values[0] == 1.0, "values are kept in range");
    const auto folder = std::filesystem::temp_directory_path() / "dropa_effect_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        ProjectStore store(folder / "work");
        check(store.create(folder / "fx.dropa", project).has_value(), "save effects");
    }
    ProjectStore store(folder / "work");
    auto opened = store.open(folder / "fx.dropa");
    check(opened && opened->tracks()[0].inserts == project.tracks()[0].inserts && opened->inserts == project.inserts, "effects come back");
    check(opened && opened->addEffect(id, "gain") > (std::max)(second, master), "new ids do not collide");
    store.close();
    check(project.removeEffect(id, first) && project.tracks()[0].inserts.size() == 1, "removed");

    // 差した音は、鳴らす音に効く
    const auto loud = [&](bool insert) {
        Player player;
        Mix mix;
        mix.channels.push_back({1, 1.0f, 1.0f});
        if (insert) mix.channels[0].inserts = {{1, "gain", true, {0.25, 0.0, 0.0, 0.0}}};
        player.metronome().setClickEnabled(false);
        player.setNotes({PlayNote{0.0, 2.0, 60, 1}});
        player.setMix(mix);
        player.start(kRate);
        std::vector<float> out(kRate * 2, 0.0f);
        player.render(out.data(), kRate, 2);
        return peak(out, 2000, 8000);
    };
    check(loud(true) < loud(false) * 0.7f && loud(false) > 0.0f, "inserts change what is heard");

    // 送り: 本線とは別に返る
    Project sending;
    const int lead = sending.addInstrumentTrack().id;
    const int bus = sending.addSend("");
    check(bus && sending.sends[0].inserts.empty(), "a new send is empty");
    check(sending.setSend(lead, bus, 0.5) && !sending.setSend(lead, 99, 0.5) && sending.addEffect(-bus, "gain") > 0, "send amounts and effects");
    const auto heard = [&](const Project& p) {
        Player player;
        player.metronome().setClickEnabled(false);
        player.setNotes({PlayNote{0.0, 2.0, 60, lead}});
        player.setMix(mixdown(p));
        player.start(kRate);
        std::vector<float> out(kRate * 2, 0.0f);
        player.render(out.data(), kRate, 2);
        return peak(out, 2000, 8000);
    };
    Project without = sending;
    without.removeSend(bus);
    check(heard(sending) > heard(without) * 1.3f, "the send adds its return");
    {
        ProjectStore keep(folder / "work2");
        std::filesystem::create_directories(folder);
        check(keep.create(folder / "send.dropa", sending).has_value(), "save sends");
    }
    ProjectStore again(folder / "work2");
    const auto back = again.open(folder / "send.dropa");
    check(back && back->sends.size() == 1 && back->sends[0].inserts.size() == 1 && back->tracks()[0].sends == sending.tracks()[0].sends, "sends come back");
    again.close();
    check(sending.removeSend(bus) && sending.tracks()[0].sends.empty(), "removing a send clears the amounts");
    std::filesystem::remove_all(folder);
}

// 画面から届く形のまま、差す・回す・外すが曲に入る
template <class ViewModel, class View, class Command, class Check>
void testEffectCommands(ViewModel& viewModel, const View& view, const Command& command, const Check& check) {
    using Json = nlohmann::json;
    viewModel.handle(command(Json{{"type", "addEffect"}, {"target", 0}, {"effect", "gain"}}));
    check(view.state["inserts"].size() == 1 && view.state["inserts"][0]["type"] == "gain", "addEffect from the screen");
    const int id = view.state["inserts"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "setEffect"}, {"target", 0}, {"id", id}, {"on", false},
                                  {"values", {0.1, 0.2, 0.3, 1.0}}, {"commit", true}}));
    check(view.state["inserts"][0]["on"] == false, "setEffect");
    viewModel.handle(command(Json{{"type", "moveEffect"}, {"target", 0}, {"id", id}, {"to", 0}}));
    viewModel.handle(command(Json{{"type", "removeEffect"}, {"target", 0}, {"id", id}}));
    check(view.state["inserts"].empty(), "removeEffect");
    const int track = view.state["tracks"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "addSend"}, {"effect", ""}, {"track", track}}));
    check(view.state["sends"].size() == 1 && view.state["tracks"][0]["sends"].size() == 1, "addSend from the screen");
    const int bus = view.state["sends"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "setSend"}, {"track", track}, {"id", bus}, {"amount", 0.7}, {"commit", true}}));
    viewModel.handle(command(Json{{"type", "setSend"}, {"id", bus}, {"level", 0.5}, {"commit", true}}));
    check(view.state["sends"][0]["level"] == 0.5 && view.state["tracks"][0]["sends"][std::to_string(bus)] == 0.7, "setSend");
    viewModel.handle(command(Json{{"type", "removeSend"}, {"id", bus}}));
    check(view.state["sends"].empty(), "removeSend");
}
