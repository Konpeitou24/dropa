#pragma once
// 曲を開く間も、区切りごとに応答を知らせる
#include <filesystem>

#include "../src/core/Alive.h"
#include "../src/core/ProjectStore.h"

template <class Check>
void testAlive(const std::filesystem::path& folder, Check check) {
    std::filesystem::create_directories(folder);
    dropa::Project project;
    project.name = "alive";
    project.addInstrumentTrack();
    dropa::ProjectStore store(folder / "work");
    check(store.create(folder / "alive.dropa", project).has_value(), "save for alive");
    store.close();
    static int beats;
    beats = 0;
    dropa::onAlive = [] { ++beats; };
    check(store.open(folder / "alive.dropa").has_value() && beats > 0, "signals alive while opening");
    dropa::onAlive = nullptr;
}
