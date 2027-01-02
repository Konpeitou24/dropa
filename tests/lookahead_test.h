#pragma once
// 先読み: キャッシュで鳴らした音が、その場で作った音と同じことを確かめる
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include "../src/core/DiskCache.h"
#include "../src/core/Drums.h"
#include "../src/core/Player.h"

namespace lookahead_test {

inline std::vector<dropa::PlayNote> song(int track) {
    std::vector<dropa::PlayNote> notes;
    for (int beat = 0; beat < 32; ++beat) {
        dropa::PlayNote drum{beat * 1.0, beat + 0.25, beat % 4 == 0 ? 49 : beat % 2 ? 38 : 36, track};
        drum.sample = dropa::drums::builtin(drum.pitch);
        notes.push_back(drum);
        if (beat % 8 == 3) notes.push_back({beat + 0.5, beat + 2.5, 60, track});  // 小節をまたぐ仮の音
    }
    return notes;
}

// seconds 秒ぶん鳴らして返す。cached なら track 7 を先読みで鳴らす
inline std::vector<float> play(const std::vector<dropa::PlayNote>& notes, bool cached, double bpm, double from,
                               double seconds) {
    dropa::Player player;
    player.metronome().setClickEnabled(false);
    player.setBpm(bpm);
    if (cached) player.enableLookahead();
    player.setNotes(notes);
    player.setMix({{{7, 0.8f, 0.6f}}, 1.0f});
    player.start(48000.0, from);
    player.waitLookahead();
    std::vector<float> out(static_cast<std::size_t>(seconds * 48000) * 2);
    player.render(out.data(), static_cast<int>(out.size() / 2), 2);
    return out;
}

inline double difference(const std::vector<float>& a, const std::vector<float>& b) {
    double worst = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) worst = (std::max)(worst, static_cast<double>(std::abs(a[i] - b[i])));
    return worst;
}

// ディスクに残して読み直した音は同じ。壊れていたら作り直し、上限を超えたら消す
template <class Check>
void disk(Check check) {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "dropa-cache-test";
    fs::remove_all(folder);
    dropa::DiskCache store(folder, "test");
    store.configure(true, 1ull << 30);
    const auto notes = song(7);
    const auto build = [&](dropa::Lookahead& lookahead) {
        lookahead.setStore(&store, 0);
        auto cache = lookahead.update({{7, notes}}, 120.0, 48000.0, 0.0).at(7);
        lookahead.wait();
        return cache;
    };
    const auto sound = [](const dropa::CachedTrack& cache) {
        std::vector<float> out(48000 * 8 * 2);
        for (std::size_t i = 0; i < out.size(); i += 2) cache.add(static_cast<long long>(i / 2), out[i], out[i + 1]);
        return out;
    };
    dropa::Lookahead first, second, third;
    const auto made = build(first);
    check(made->saved() && store.usage() > 0, "finished cache is written to disk");
    const auto loaded = build(second);
    check(loaded->complete() && loaded->buildMillis() == 0 && difference(sound(*made), sound(*loaded)) == 0.0,
          "loaded cache sounds the same without rebuilding");
    for (const auto& entry : fs::directory_iterator(folder)) fs::resize_file(entry.path(), 100);
    const auto rebuilt = build(third);
    check(rebuilt->complete() && difference(sound(*made), sound(*rebuilt)) == 0.0, "broken file is rebuilt");
    check(store.key(*made) != store.key(dropa::CachedTrack(7, 121.0, 48000.0, notes)), "tempo changes the name");
    store.configure(true, 0);
    check(store.usage() == 0, "files over the limit are removed");
    store.configure(false, 1ull << 30);
    dropa::Lookahead fourth;
    build(fourth);
    check(store.usage() == 0, "light tracks stay off the disk");
    fs::remove_all(folder);
}

// 鳴っている途中で音の準備が止まったら、待った後に知らせる
template <class Check>
void stall(Check check) {
    std::vector<dropa::PlayNote> notes;
    for (int beat = 0; beat < 4000; ++beat) {
        dropa::PlayNote note{beat * 1.0, beat + 0.9, 36, 7};
        note.bass808 = true;
        notes.push_back(note);
    }
    dropa::Player player;
    player.enableLookahead();
    player.setWaitSeconds(1.0);
    player.setNotes(notes);
    player.start(48000.0, 0.0);
    std::vector<float> block(256 * 2);
    for (int i = 0; i < 10000 && player.metronome().position() == 0.0; ++i) {
        player.render(block.data(), 256, 2);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    player.cancelLookahead();  // 作るのが止まった状態にする
    bool early = player.timedOut();
    double before = -1.0;
    while (player.metronome().position() != before) {
        before = player.metronome().position();
        player.render(block.data(), 256, 2);
    }
    for (int i = 0; i < 48000 * 2 / 256; ++i) player.render(block.data(), 256, 2);
    const double bars = before / 4.0;
    check(!early && player.timedOut() && !player.stallReport().empty(), "a long wait asks to stop");
    check(std::ceil(bars) - bars < 0.01, "pauses just before the bar line");
}

template <class Check>
void run(Check check) {
    {  // 停止中に差し込み音源へ替えたトラックは、前に内蔵の音で作った先読みを捨てる
        dropa::Player player;
        player.setBpm(120);
        player.enableLookahead();
        player.setNotes(song(7));
        player.waitLookahead();
        const bool had = !player.takeWaves().empty();
        player.setExternalTracks({7});
        player.setNotes(song(7));
        const auto gone = player.takeWaves();
        check(had && gone.size() == 1 && gone[0].bars == 0, "a track switched to a plugin while stopped is not read ahead");
    }
    const auto notes = song(7);
    const auto live = play(notes, false, 120.0, 0.0, 8.0);
    check(difference(live, play(notes, true, 120.0, 0.0, 8.0)) < 1e-6, "cached playback sounds the same");
    // 途中の小節から: 前の小節から続く余韻も入っている
    const auto middle = play(notes, true, 120.0, 8.0, 4.0);
    const std::vector<float> expected(live.begin() + 4 * 48000 * 2, live.begin() + 8 * 48000 * 2);
    check(difference(expected, middle) < 1e-6, "cache from the middle keeps earlier tails");

    dropa::Lookahead lookahead;
    const auto first = lookahead.update({{7, notes}, {8, song(8)}}, 120.0, 48000.0, 20.0).at(7);
    lookahead.wait();
    check(first->complete() && lookahead.update({{7, notes}}, 120.0, 48000.0, 0.0).at(7) == first,
          "unchanged notes keep the cache");
    auto edited = notes;
    edited.back().velocity = 0.3f;
    const auto second = lookahead.update({{7, edited}}, 120.0, 48000.0, 0.0).at(7);
    check(second != first && second->has(0) && second->has(6), "bars before an edit are kept");
    lookahead.wait();
    check(second->complete() && second->peaks(0) && (*second->peaks(0))[0] > 0, "edited bars and their peaks are rebuilt");

    // 波形は、変わった分だけ渡る
    dropa::Player waves;
    waves.enableLookahead();
    waves.setNotes(notes);
    waves.waitLookahead();
    const auto all = waves.takeWaves();
    check(all.size() == 1 && static_cast<int>(all[0].set.size()) == all[0].bars && waves.takeWaves().empty() &&
              !waves.wavesPending(), "every built bar is sent once");
    waves.setNotes(edited);
    waves.waitLookahead();
    const auto changes = waves.takeWaves();
    check(changes.size() == 1 && static_cast<int>(changes[0].set.size()) < changes[0].bars, "only changed bars are sent");
    waves.setNotes({});
    const auto gone = waves.takeWaves();
    check(gone.size() == 1 && gone[0].bars == 0, "a silent track clears its wave");

    // 再生中の打ち替え: 作り直した音に替わっても、止まらず鳴り続ける
    dropa::Player player;
    player.metronome().setClickEnabled(false);
    player.enableLookahead();
    player.setNotes(notes);
    player.setMix({{{7, 0.8f, 0.6f}}, 1.0f});
    player.start(48000.0, 0.0);
    player.waitLookahead();
    std::vector<float> out(48000 * 2);
    player.render(out.data(), 48000, 2);
    player.setNotes(edited);
    player.render(out.data(), 48000, 2);
    player.waitLookahead();
    player.render(out.data(), 48000, 2);
    const std::vector<float> third(live.begin() + 2 * 48000 * 2, live.begin() + 3 * 48000 * 2);
    check(player.loading() < 0 && difference(third, out) < 1e-6, "playback goes on across an edit");
    disk(check);
    stall(check);
}


// 差し込み音源も、先読み専用の音源があれば先に作る。鳴らす方の音源は音を出さない
struct Tone : dropa::IInstrument {
    float value;
    bool on = false;
    int deaf = 0, asleep = 0;  // 始め直してから deaf サンプルは、頼まれても鳴らさない(そういう音源がある)
    explicit Tone(float v) : value(v) {}
    void prepare(double, int) override {}
    void reset() override { on = false, asleep = deaf; }
    void process(const dropa::NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override {
        std::size_t next = 0;
        for (int i = 0; i < frames; ++i) {
            for (; next < count && events[next].offset == i; ++next) on = events[next].on && asleep == 0;
            if (asleep > 0) --asleep;
            if (on) left[i] += value, right[i] += value;
        }
    }
};

template <class Check>
void plugin(Check check) {
    const std::vector<dropa::PlayNote> notes{{0.0, 4.0, 60, 7}};
    dropa::Player player;
    player.metronome().setClickEnabled(false);
    player.setBpm(120.0);
    player.enableLookahead();
    player.setInstruments({{7, std::make_shared<Tone>(0.0f)}});  // 鳴らす方は無音にして、区別する
    player.setMix({{{7, 1.0f, 1.0f}}, 1.0f});
    const auto reader = std::make_shared<Tone>(0.25f);
    const auto sound = [&](std::uint64_t stamp) {
        player.setReaders({{7, {reader, stamp}}});
        player.setNotes(notes);
        player.start(48000.0);
        player.waitLookahead();
        std::vector<float> out(2 * 4800);
        player.render(out.data(), 4800, 2);
        return out.back();
    };
    const float first = sound(1);
    check(first > 0.1f && !player.takeWaves().empty(), "a plugin track is read ahead and shows its waveform");
    player.cancelLookahead();
    reader->deaf = 24000;
    check(sound(3) > 0.1f, "the first note survives a plugin that is deaf just after a reset");
    player.cancelLookahead();
    reader->value = 0.5f;
    check(sound(2) > first * 1.5f, "a changed plugin setting is read ahead again");
}

// 読み込みに時間のかかる音源: 指定の時刻までは何も鳴らさない
struct Slow : dropa::IInstrument {
    std::chrono::steady_clock::time_point ready;
    explicit Slow(int millis) : ready(std::chrono::steady_clock::now() + std::chrono::milliseconds(millis)) {}
    void prepare(double, int) override {}
    void reset() override {}
    void process(const dropa::NoteEvent*, std::size_t, float* left, float* right, int frames) noexcept override {
        for (int i = 0; std::chrono::steady_clock::now() >= ready && i < frames; ++i) left[i] = right[i] = 0.5f;
    }
};

// いつまでも支度の終わらない音源でも、鳴り始める前の待ちは時間切れになる
template <class Check>
void neverReady(Check check) {
    dropa::Player player;
    player.enableLookahead();
    const auto far = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 600000;
    player.setExternalTracks({7});
    player.setReaders({{7, {std::make_shared<Slow>(0), 1, far}}});
    player.setNotes({{0.0, 4.0, 60, 7}});
    player.start(48000.0, 0.0);
    std::vector<float> block(4800 * 2);
    const auto seconds = [&](int count) {
        for (int i = 0; i < count * 10; ++i) player.render(block.data(), 4800, 2);
    };
    seconds(20);
    check(!player.timedOut() && player.loading() >= 0, "a slow start keeps waiting for a while");
    seconds(15);
    check(player.timedOut() && !player.stallReport().empty(), "a start that never gets ready gives up");
}

// 一度鳴った音源の、受け持たない高さの音(無音)は待ち直さない
struct Partial : dropa::IInstrument {
    bool on = false;
    void prepare(double, int) override {}
    void reset() override { on = false; }
    void process(const dropa::NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept override {
        for (std::size_t i = 0; i < count; ++i) on = events[i].on && events[i].pitch == 60;
        for (int i = 0; on && i < frames; ++i) left[i] = right[i] = 0.5f;
    }
};

template <class Check>
void silentNotes(Check check) {
    const auto began = std::chrono::steady_clock::now();
    const auto loaded = std::chrono::duration_cast<std::chrono::milliseconds>(began.time_since_epoch()).count();
    dropa::Lookahead lookahead;
    const auto& tracks = lookahead.update({{7, {{0.0, 1.0, 60, 7}, {8.0, 9.0, 10, 7}}}}, 120.0, 48000.0, 0.0,
                                          {{7, {std::make_shared<Partial>(), 1, loaded}}});
    lookahead.wait();
    check(tracks.at(7)->complete() && std::chrono::steady_clock::now() - began < std::chrono::seconds(4),
          "silent notes of a loaded plugin are not waited for");
}

template <class Check>
void slowPlugin(Check check) {
    const auto heard = [](long long readyAt) {
        dropa::Lookahead lookahead;
        const auto& tracks = lookahead.update({{7, {{0.0, 4.0, 60, 7}}}}, 120.0, 48000.0, 0.0,
                                              {{7, {std::make_shared<Slow>(600), 1, readyAt}}});
        lookahead.wait();
        return tracks.at(7)->bar(0) != nullptr;
    };
    const auto loaded = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    check(heard(loaded), "a plugin still loading is not cached as a silent bar");
    check(!heard(0), "long after loading, silence is accepted as it is");
}

// 同じ音源の2トラックは、先読みでも同時には動かさない
struct Probe : dropa::IInstrument {
    std::atomic<int>* busy;
    std::atomic<bool>* crowded;
    Probe(std::atomic<int>* b, std::atomic<bool>* c) : busy(b), crowded(c) {}
    void prepare(double, int) override {}
    void reset() override {}
    void process(const dropa::NoteEvent*, std::size_t, float*, float*, int) noexcept override {
        if (busy->fetch_add(1) > 0) *crowded = true;
        std::this_thread::sleep_for(std::chrono::microseconds(100));
        busy->fetch_sub(1);
    }
};

template <class Check>
void samePlugin(Check check) {
    std::atomic<int> busy{0};
    std::atomic<bool> crowded{false};
    dropa::Readers readers;
    std::map<int, std::vector<dropa::PlayNote>> notes;
    for (const int id : {1, 2}) {
        readers[id] = {std::make_shared<Probe>(&busy, &crowded), 1, 0, "piano"};
        notes[id] = {{0.0, 4.0, 60, id}};
    }
    dropa::Lookahead lookahead;
    lookahead.update(notes, 120.0, 48000.0, 0.0, readers);
    lookahead.wait();
    check(!crowded, "one plug-in is never read ahead twice at once");
}

// 1回だけ落ちる音源。始め直すと直り、ずっと 0.5 を出す
struct Crashing : dropa::IInstrument {
    int calls = 0;
    bool down = false, crashed = false;
    bool broken() const noexcept override { return down; }
    void prepare(double, int) override {}
    void reset() override { down = false; }
    void process(const dropa::NoteEvent*, std::size_t, float* left, float* right, int frames) noexcept override {
        if (!crashed && ++calls > 300) crashed = down = true;
        for (int i = 0; !down && i < frames; ++i) left[i] = right[i] = 0.5f;
    }
};

template <class Check>
void crashedPlugin(Check check) {
    auto plugin = std::make_shared<Crashing>();
    dropa::Readers readers;
    readers[1] = {plugin, 1, 0, ""};
    dropa::Lookahead lookahead;
    const auto& tracks = lookahead.update({{1, {{0.0, 8.0, 60, 1}}}}, 120.0, 48000.0, 0.0, readers);
    lookahead.wait();
    const auto& cache = *tracks.at(1);
    bool sounding = plugin->crashed;
    for (long long frame = 0; frame < cache.barStart(2); frame += 4800) {
        float left = 0.0f, right = 0.0f;
        cache.add(frame, left, right);
        sounding = sounding && left > 0.0f;
    }
    check(sounding, "bars lost to a crashed plug-in are read ahead again");
}
}  // namespace lookahead_test

namespace lookahead_test {
// 出力の速さが変わったら、先読みした音を作り直す
template <class Check>
void rateChange(Check check) {
    plugin(check);  // 差し込み音源の分も
    samePlugin(check);
    crashedPlugin(check);
    slowPlugin(check);
    neverReady(check);
    silentNotes(check);
    dropa::Player player;
    player.enableLookahead();
    player.setNotes(song(7));
    player.waitLookahead();
    player.start(44100);
    player.waitLookahead();
    std::vector<float> block(2 * 4410, 0.0f);
    float peak = 0.0f;
    for (int i = 0; i < 10; ++i) {
        player.render(block.data(), 4410, 2);
        for (const float v : block) peak = std::fmax(peak, std::fabs(v));
    }
    check(player.loading() < 0 && peak > 0.05f, "lookahead follows a new output rate");
}
}  // namespace lookahead_test
