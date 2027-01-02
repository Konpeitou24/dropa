// VST3 の音源を読み込んで鳴らすまでのテスト。引数に部品の場所を渡すと、実際の読み込みと調査も確かめる(Windows)
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <vector>

#include "../src/core/PathText.h"
#include "../src/core/Player.h"
#include "../src/core/ProjectStore.h"
#include "../src/viewmodel/MainViewModel.h"
#include "fake_vst3.h"

#ifdef _WIN32
#include <objbase.h>

#include "../src/platform/PluginHost.h"
#include "../src/platform/ReaderProcess.h"
#endif

using namespace dropa;
namespace fs = std::filesystem;

namespace {

#define CHECK(x)                                                   \
    do {                                                           \
        if (!(x)) {                                                \
            std::printf("vst3 test failed: line %d\n", __LINE__);  \
            std::exit(1);                                          \
        }                                                          \
    } while (false)

bool closeTo(float a, float b) { return std::fabs(a - b) < 1e-4f; }

fake::Factory factory;

std::shared_ptr<vst3::Instrument> make() { return vst3::Instrument::create(factory, fake::kSynthHex, nullptr); }

float play(IInstrument& instrument, std::vector<NoteEvent> events) {
    float left[256] = {}, right[256] = {};
    instrument.process(events.data(), events.size(), left, right, 256);
    CHECK(closeTo(left[255], right[255]));
    return left[255];
}

void instrument() {
    const auto classes = vst3::listClasses(factory);
    CHECK(classes.size() == 2 && !classes[1].instrument && classes[0].instrument && classes[0].id == fake::kSynthHex && classes[0].name == "Fake Synth");
    CHECK(!vst3::Instrument::create(factory, "00", nullptr));
    auto synth = make();
    CHECK(synth);
    synth->prepare(48000, 256);
    CHECK(closeTo(play(*synth, {{0, 60, true, 0.8f}}), 0.4f));
    CHECK(closeTo(play(*synth, {{0, 60, false}}), 0.0f));
    // 鳴らしっぱなしでも reset で止まる
    play(*synth, {{0, 60, true, 1.0f}});
    synth->reset();
    CHECK(closeTo(play(*synth, {}), 0.0f));
    // 状態を保存して、別の1台に戻す
    const float half = 0.25f;
    synth->setState({std::string(reinterpret_cast<const char*>(&half), sizeof(half)), ""});
    auto other = make();
    other->setState(synth->state());
    other->prepare(48000, 256);
    CHECK(closeTo(play(*other, {{0, 60, true, 1.0f}}), 0.25f));
}

void player() {
    Player player;
    auto synth = make();
    player.setInstruments({{1, synth}});
    player.metronome().setClickEnabled(false);
    player.start(48000);
    player.setMix({{{1, 1.0f, 1.0f}}});
    player.audition({0.0, 0.0, 60, 1}, 0.01);
    std::vector<float> out(512 * 2);
    player.render(out.data(), 512, 2);
    CHECK(std::fabs(out[100]) > 0.1f);  // 試し聞きは差し込み音源で鳴り
    player.render(out.data(), 512, 2);
    CHECK(closeTo(out[1000], 0.0f));  // 決めた長さで離れる
}

struct View : IViewChannel {
    std::string state, plugins;
    int errors = 0;
    void send(const std::string& message) override {
        const auto json = nlohmann::json::parse(message);
        if (json.at("type") == "state") state = message;
        if (json.at("type") == "error") ++errors;
    }
};
struct Saver : IAutoSaver {
    void schedule() override {}
    void cancel() override {}
};
struct Audio : IAudioEngine {
    Instruments instruments;
    EffectPlugins effects;
    void setEffectPlugins(const EffectPlugins& next) override { effects = next; }
    bool play(double) override { return true; }
    void stop() override {}
    bool isPlaying() const override { return false; }
    void setBpm(double) override {}
    void setClickEnabled(bool) override {}
    long long beat() const override { return 0; }
    void setNotes(std::vector<PlayNote>) override {}
    void setMix(Mix) override {}
    Levels takeLevels() override { return {}; }
    void setInstruments(const Instruments& next) override { instruments = next; }
    Readers readers;
    void setReaders(const Readers& value) override { readers = value; }
    void audition(const PlayNote&, double, Mix) override {}
};
struct Host : IPluginHost {
    std::shared_ptr<IInstrument> load(const PluginRef& plugin) override {
        if (plugin.path != "synth") return nullptr;
        auto synth = vst3::Instrument::create(factory, plugin.classId, nullptr, plugin.effect);
        synth->setState({plugin.component ? *plugin.component : "", ""});
        return synth;
    }
    std::pair<std::string, std::string> state(IInstrument& instrument) override {
        auto* synth = dynamic_cast<vst3::Instrument*>(&instrument);
        return synth ? std::make_pair(synth->state().component, std::string()) : std::make_pair(std::string(), std::string());
    }
    void restore(IInstrument& instrument, const std::string& component, const std::string&) override {
        if (auto* synth = dynamic_cast<vst3::Instrument*>(&instrument)) synth->setState({component, ""});
    }
    bool openEditor(const std::shared_ptr<IInstrument>&, const std::string&) override { return true; }
    void closeEditor(IInstrument&) override {}
    void setOnEdit(std::function<void()>) override {}
    void scan(const std::vector<std::string>&) override {}
    std::vector<FoundPlugin> found() const override { return {}; }
    bool scanning() const override { return false; }
    bool takeFound() override { return false; }
};

std::string setPlugin(const char* path) {
    return nlohmann::json{{"type", "setPlugin"}, {"id", 1}, {"path", path}, {"classId", fake::kSynthHex}, {"name", "Fake"}}.dump();
}

// 曲に入れて、保存して、開き直す
void project(const fs::path& work) {
    ProjectStore store(work / "work");
    View view;
    Saver saver;
    Audio audio;
    Host host;
    MainViewModel model(store, view, saver, audio, {}, work);
    model.setPluginHost(host);
    model.handle(R"({"type":"create","name":"song","bpm":120})");
    model.handle(R"({"type":"addTrack"})");
    model.handle(setPlugin("synth"));
    CHECK(audio.instruments.count(1) == 1);
    // 先読み専用にもう1つ読み込む。鳴らす方の設定を変えたら、再生する時に写し直す
    CHECK(audio.readers.count(1) == 1 && audio.readers[1].instrument != audio.instruments[1]);
    const std::uint64_t before = audio.readers[1].stamp;
    const float quarter = 0.25f;
    static_cast<vst3::Instrument&>(*audio.instruments[1])
        .setState({std::string(reinterpret_cast<const char*>(&quarter), sizeof(quarter)), ""});
    model.pluginEdited();
    model.save();
    CHECK(audio.readers[1].stamp != before);
    audio.readers[1].instrument->prepare(48000, 256);
    CHECK(closeTo(play(*audio.readers[1].instrument, {{0, 60, true, 1.0f}}), 0.25f));
    model.handle(R"({"type":"home"})");  // 閉じる時に状態も保存する
    CHECK(audio.instruments.empty());
    model.handle(nlohmann::json{{"type", "open"}, {"path", toUtf8(work / "song.dropa")}}.dump());
    CHECK(audio.instruments.count(1) == 1 && view.errors == 0);
    audio.instruments[1]->prepare(48000, 256);
    CHECK(closeTo(play(*audio.instruments[1], {{0, 60, true, 1.0f}}), 0.25f));
    CHECK(view.state.find("\"missing\":false") != std::string::npos);
    // 内蔵の音へ戻して、取り消すと、同じ状態の音源が戻る
    model.handle(R"({"type":"setBass808","id":1,"bass808":false})");
    CHECK(audio.instruments.empty());
    model.handle(R"({"type":"undo"})");
    CHECK(audio.instruments.count(1) == 1);
    // 無い音源は、指定を残したまま無音
    model.handle(setPlugin("gone"));
    CHECK(view.errors == 1 && view.state.find("\"missing\":true") != std::string::npos);
    audio.instruments[1]->prepare(48000, 256);
    CHECK(closeTo(play(*audio.instruments[1], {{0, 60, true, 1.0f}}), 0.0f));
}

float through(EffectUnit& unit, float input) {
    float left[256], right[256];
    for (int i = 0; i < 256; ++i) left[i] = right[i] = input;
    unit.process(120, left, right, 256);
    CHECK(closeTo(left[255], right[255]));
    return left[255];
}

// インサートに差して、鳴らして、保存して、開き直す
void effect(const fs::path& work) {
    ProjectStore store(work / "work");
    View view;
    Saver saver;
    Audio audio;
    Host host;
    MainViewModel model(store, view, saver, audio, {}, work);
    model.setPluginHost(host);
    model.handle(R"({"type":"create","name":"fx","bpm":120})");
    model.handle(nlohmann::json{{"type", "addEffect"}, {"target", 0}, {"effect", "vst3"}, {"path", "synth"},
                                {"classId", fake::kEffectHex}, {"name", "Fake Effect"}}.dump());
    CHECK(audio.effects.size() == 1 && view.errors == 0);
    const int id = audio.effects.begin()->first;
    auto unit = audio.effects.begin()->second;
    unit->prepare(48000);
    CHECK(closeTo(through(*unit, 0.8f), 0.4f));
    // 鳴らす側の列にも効く
    Player player;
    player.metronome().setClickEnabled(false);
    player.setEffectPlugins(audio.effects);
    player.setMix(mixdown(*store.open(store.currentFile())));
    // 画面で変えた状態が曲に残る
    const float quarter = 0.25f;
    std::dynamic_pointer_cast<vst3::Instrument>(unit)
        ->setState({std::string(reinterpret_cast<const char*>(&quarter), sizeof(quarter)), ""});
    model.pluginEdited();
    model.save();
    model.handle(R"({"type":"home"})");
    CHECK(audio.effects.empty());
    model.handle(nlohmann::json{{"type", "open"}, {"path", toUtf8(work / "fx.dropa")}}.dump());
    CHECK(audio.effects.count(id) == 1 && view.errors == 0);
    audio.effects[id]->prepare(48000);
    CHECK(closeTo(through(*audio.effects[id], 0.8f), 0.2f));
    CHECK(view.state.find("Fake Effect") != std::string::npos);
    // 外して取り消すと、同じ状態で戻る
    model.handle(nlohmann::json{{"type", "removeEffect"}, {"target", 0}, {"id", id}}.dump());
    CHECK(audio.effects.empty());
    model.handle(R"({"type":"undo"})");
    CHECK(audio.effects.count(id) == 1);
    audio.effects[id]->prepare(48000);
    CHECK(closeTo(through(*audio.effects[id], 0.8f), 0.2f));
}

#ifdef _WIN32
// 本物と同じ道筋: 別のプロセスで調べて、DLL を読み込んで鳴らす
void real(const fs::path& plugin, const fs::path& work) {
    platform::PluginHost host(NoErrorLog::instance(), work / "plugins", nullptr);
    const std::string path = toUtf8(fs::absolute(plugin));
    host.scan({path});
    for (int i = 0; i < 600 && host.found().empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto found = host.found();
    CHECK(found.size() == 2 && !found[1].instrument && found[0].instrument && found[0].category == "synth" && found[0].classId == fake::kSynthHex);
    const auto synth = host.load({path, fake::kSynthHex, "Fake Synth"});
    CHECK(synth);
    synth->prepare(48000, 256);
    CHECK(closeTo(play(*synth, {{0, 60, true, 0.8f}}), 0.4f));
    CHECK(!host.state(*synth).first.empty());

    // 先読み用は別のプロセス。同じ音源を2つ並べても、それぞれが鳴る
    const auto one = host.loadReader({path, fake::kSynthHex, "Fake Synth"});
    const auto two = host.loadReader({path, fake::kSynthHex, "Fake Synth"});
    CHECK(one && two && host.isolated(*one) && host.isolated(*two) && !host.isolated(*synth));
    one->prepare(48000, 256);
    two->prepare(48000, 256);
    const float quarter = 0.25f;
    host.restore(*two, std::string(reinterpret_cast<const char*>(&quarter), sizeof(quarter)), "");
    CHECK(closeTo(play(*one, {{0, 60, true, 0.8f}}), 0.4f));
    CHECK(closeTo(play(*two, {{0, 60, true, 1.0f}}), 0.25f));
    one->reset();
    CHECK(closeTo(play(*one, {}), 0.0f));
    // 落ちても本体は無事。始め直すと、同じ状態で起動し直す
    play(*two, {{0, 0, true, 1.0f}});
    CHECK(two->broken() && !one->broken());
    two->reset();
    CHECK(!two->broken() && closeTo(play(*two, {{0, 60, true, 1.0f}}), 0.25f));
}
#endif

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    if (platform::runPluginScanProcess()) return 0;
    if (platform::runReadAheadProcess()) return 0;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#endif
    const fs::path work = fs::temp_directory_path() / "dropa-vst3-test";
    std::error_code error;
    fs::remove_all(work, error);
    fs::create_directories(work);
    instrument();
    player();
    project(work);
    effect(work);
#ifdef _WIN32
    if (argc > 1) real(argv[1], work);
#else
    (void)argc;
    (void)argv;
#endif
    fs::remove_all(work, error);
    std::printf("vst3 tests OK\n");
    return 0;
}
