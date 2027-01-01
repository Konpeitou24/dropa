#pragma once
#include <cmath>
#include <vector>

#include "../src/core/Effects.h"
#include "../src/core/Player.h"
#include "../src/core/ProjectStore.h"

// 差すと音を半分にするだけの、テスト用のエフェクト
struct HalfEffect : dropa::EffectUnit {
    void prepare(double) override {}
    void process(double, float* left, float* right, int frames) noexcept override {
        for (int i = 0; i < frames; ++i) {
            left[i] *= 0.5f;
            right[i] *= 0.5f;
        }
    }
};

template <class Check>
void testEffects(const Check& check) {
    using namespace dropa;
    constexpr int kRate = 8000;
    const auto peak = [](const std::vector<float>& v, int from, int to) {
        float top = 0;
        for (int i = from; i < to; ++i) top = (std::max)(top, std::abs(v[i]));
        return top;
    };

    Project project;
    const int id = project.addInstrumentTrack().id;
    const int first = project.addPluginEffect(id, gainPlugin()), master = project.addPluginEffect(0, gainPlugin(0.75));
    const int second = project.addPluginEffect(id, gainPlugin());
    check(first && second && master && !project.addPluginEffect(id, {}) && !project.addPluginEffect(999, gainPlugin()), "effects are added");
    check(project.moveEffect(id, second, 0) && project.tracks()[0].inserts[0].id == second, "and reordered");
    check(project.setEffect(id, first, false) && !project.tracks()[0].inserts[1].on, "switched off");
    const auto folder = std::filesystem::temp_directory_path() / "dropa_effect_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        ProjectStore store(folder / "work");
        check(store.create(folder / "fx.dropa", project).has_value(), "save effects");
    }
    ProjectStore store(folder / "work");
    auto opened = store.open(folder / "fx.dropa");
    check(opened && opened->inserts.size() == 1 && opened->inserts[0].id == master && opened->inserts[0].plugin->path == kGainFile &&
              *opened->inserts[0].plugin->component == *project.inserts[0].plugin->component,
          "effects come back with their state");
    check(opened && opened->addPluginEffect(id, gainPlugin()) > (std::max)(second, master), "new ids do not collide");
    store.close();
    check(project.removeEffect(id, first) && project.tracks()[0].inserts.size() == 1, "removed");

    // 差した音は、鳴らす音に効く
    const auto heard = [&](const Mix& mix, const EffectPlugins& plugins, int track) {
        Player player;
        player.metronome().setClickEnabled(false);
        player.setNotes({PlayNote{0.0, 2.0, 60, track}});
        player.setEffectPlugins(plugins);
        player.setMix(mix);
        player.start(kRate);
        std::vector<float> out(kRate * 2, 0.0f);
        player.render(out.data(), kRate, 2);
        return peak(out, 2000, 8000);
    };
    Mix mix;
    mix.channels.push_back({1, 1.0f, 1.0f});
    const float dry = heard(mix, {}, 1);
    mix.channels[0].inserts = {Effect{7, true}};
    const EffectPlugins half{{7, std::make_shared<HalfEffect>()}};
    check(dry > 0.0f && heard(mix, half, 1) < dry * 0.7f, "inserts change what is heard");
    check(std::abs(heard(mix, {}, 1) - dry) < 1e-6f, "one that is not loaded lets the sound through");

    // 送り: 本線とは別に返る
    Project sending;
    const int lead = sending.addInstrumentTrack().id;
    const int bus = sending.addSend();
    check(bus && sending.sends[0].inserts.empty(), "a new send is empty");
    const int back = sending.addPluginEffect(-bus, gainPlugin());
    check(sending.setSend(lead, bus, 0.5) && !sending.setSend(lead, 99, 0.5) && back > 0, "send amounts and effects");
    const EffectPlugins returned{{back, std::make_shared<HalfEffect>()}};
    Project without = sending;
    without.removeSend(bus);
    check(heard(mixdown(sending), returned, lead) > heard(mixdown(without), {}, lead) * 1.1f, "the send adds its return");
    {
        ProjectStore keep(folder / "work2");
        check(keep.create(folder / "send.dropa", sending).has_value(), "save sends");
    }
    ProjectStore again(folder / "work2");
    const auto restored = again.open(folder / "send.dropa");
    check(restored && restored->sends.size() == 1 && restored->sends[0].inserts.size() == 1 && restored->tracks()[0].sends == sending.tracks()[0].sends,
          "sends come back");
    again.close();
    check(sending.removeSend(bus) && sending.tracks()[0].sends.empty(), "removing a send clears the amounts");
    std::filesystem::remove_all(folder);
}

// 画面から届く形のまま、差す・切る・外すが曲に入る
template <class ViewModel, class View, class Command, class Check>
void testEffectCommands(ViewModel& viewModel, const View& view, const Command& command, const Check& check) {
    using Json = nlohmann::json;
    viewModel.handle(command(Json{{"type", "addEffect"}, {"target", 0}, {"effect", "gain"}}));
    check(view.state["inserts"].size() == 1 && view.state["inserts"][0]["type"] == "gain", "addEffect from the screen");
    const int id = view.state["inserts"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "setEffect"}, {"target", 0}, {"id", id}, {"on", false}}));
    check(view.state["inserts"][0]["on"] == false, "setEffect");
    viewModel.handle(command(Json{{"type", "moveEffect"}, {"target", 0}, {"id", id}, {"to", 0}}));
    viewModel.handle(command(Json{{"type", "removeEffect"}, {"target", 0}, {"id", id}}));
    check(view.state["inserts"].empty(), "removeEffect");
    const int track = view.state["tracks"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "addSend"}, {"track", track}}));
    check(view.state["sends"].size() == 1 && view.state["tracks"][0]["sends"].size() == 1, "addSend from the screen");
    const int bus = view.state["sends"][0]["id"].template get<int>();
    viewModel.handle(command(Json{{"type", "setSend"}, {"track", track}, {"id", bus}, {"amount", 0.7}, {"commit", true}}));
    viewModel.handle(command(Json{{"type", "setSend"}, {"id", bus}, {"level", 0.5}, {"commit", true}}));
    check(view.state["sends"][0]["level"] == 0.5 && view.state["tracks"][0]["sends"][std::to_string(bus)] == 0.7, "setSend");
    viewModel.handle(command(Json{{"type", "removeSend"}, {"id", bus}}));
    check(view.state["sends"].empty(), "removeSend");
}
