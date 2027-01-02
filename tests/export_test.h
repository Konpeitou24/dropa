#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "../src/core/Exporter.h"

// WAV の data の大きさと、左右それぞれの最大
struct WavInfo {
    std::uint32_t bytes = 0;
    int left = 0, right = 0;
};
inline WavInfo readWav16(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    WavInfo info;
    if (all.size() < 44 || all.compare(0, 4, "RIFF") != 0) return info;
    std::memcpy(&info.bytes, all.data() + 40, 4);
    if (info.bytes != all.size() - 44) return {};
    for (std::size_t i = 44; i + 3 < all.size(); i += 4) {
        std::int16_t l = 0, r = 0;
        std::memcpy(&l, all.data() + i, 2);
        std::memcpy(&r, all.data() + i + 2, 2);
        info.left = (std::max)(info.left, std::abs(static_cast<int>(l)));
        info.right = (std::max)(info.right, std::abs(static_cast<int>(r)));
    }
    return info;
}

template <class Check>
void testExport(const Check& check) {
    using namespace dropa;
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "dropa_export_test";
    fs::remove_all(folder);

    Project project;
    project.setBpm(120.0);
    const int a = project.addInstrumentTrack().id;
    const int b = project.addInstrumentTrack().id;
    project.addInstrumentTrack();  // 中身が無いので書き出さない
    project.setNotes(a, 0, 4, {{60, 0, 1}});
    project.setNotes(b, 0, 4, {{67, 1, 1}});
    project.setChannel(a, 1.0, -1.0, false, false);

    ExportOptions options;
    options.format = "wav16";
    options.folder = folder;
    options.song = "my:song";
    options.names = {{a, "lead"}, {b, "lead"}};
    options.rate = 8000;
    const WriterFactory writers = [](const fs::path& file, const std::string& format, int rate, double) {
        return openWav(file, format, rate);
    };
    const auto run = [&](const ExportOptions& chosen) {
        ExportJob job(project, chosen, {}, writers);
        while (!job.done()) job.step(std::chrono::milliseconds(1));
        check(job.error().empty(), "export ends without error");
        return job.result();
    };

    const fs::path mix = run(options);
    check(mix == folder / "my_song" / "my_song.wav", "the mix is named after the song");
    const WavInfo first = readWav16(mix);  // 2 拍 = 1 秒 と余韻 2 秒
    check(first.bytes == 8000u * 3 * 4 && first.left > 0 && first.right > 0, "the mix holds the whole song and its tail");
    check(run(options) == folder / "my_song" / "my_song_1.wav", "an export never overwrites");

    options.split = true;
    const auto plan = planExport(project, options);
    check(plan.size() == 2 && plan[0].name == "my_song_lead" && plan[1].name == "my_song_lead_1", "one file per sounding track");
    const fs::path stems = run(options);
    const WavInfo left = readWav16(stems / "my_song_lead.wav"), centre = readWav16(stems / "my_song_lead_1.wav");
    check(left.left > 0 && left.right == 0 && centre.right > 0, "stems keep the pan");
    check(left.bytes == first.bytes && centre.bytes == first.bytes, "stems are all the same length");
    options.center = true;
    const fs::path centred = run(options);
    check(readWav16(centred / "my_song_lead.wav").right > 0, "pans can be centered");

    options.container = "zip";
    const fs::path zip = run(options);
    check(zip.extension() == ".zip" && fs::file_size(zip) > 100, "stems go into a zip");
    int leftovers = 0;
    for (const auto& entry : fs::directory_iterator(folder / "my_song")) {
        leftovers += entry.path().filename().string().rfind(".dropa-export", 0) == 0;
    }
    check(leftovers == 0, "nothing is left beside the zip");

    options.container = "folder";
    options.songFolder = false;
    {
        ExportJob job(project, options, {}, writers);
        job.step(std::chrono::milliseconds(0));
        check(!job.done() && job.progress() > 0.0, "a long export comes in slices");
        job.cancel();
    }
    check(!fs::exists(folder / "my_song_stems"), "cancel removes what it made");
    project.setChannel(a, 1.0, 0.0, true, false);
    project.setChannel(b, 1.0, 0.0, true, false);
    ExportJob silent(project, options, {}, writers);
    check(silent.done() && silent.error() == "empty", "nothing to export when every track is muted");
    testEffects(check);

    // ミュートしたトラックは長さに入れない。エフェクトなしは、全部のセンドを外す
    {
        Project muted = project;
        muted.setChannel(a, 1.0, 0.0, false, false);
        muted.setChannel(b, 1.0, 0.0, true, false);
        muted.setNotes(b, 0, 64, {{67, 60, 1}});
        for (int i = 0; i < 4; ++i) muted.addSend();
        options.split = false;
        options.dry = true;
        ExportJob job(muted, options, {}, writers);
        while (!job.done()) job.step(std::chrono::milliseconds(1));
        check(job.error().empty() && readWav16(job.result()).bytes < 8000u * 5 * 4, "a muted track does not make the file longer");
    }
    // ドラムを分けても、エフェクトとセンドは付いてくる
    {
        Project kit;
        const int drum = kit.addInstrumentTrack().id;
        kit.setDrum(drum, true);
        kit.setNotes(drum, 0, 4, {{36, 0, 1}, {38, 1, 1}});
        const int effect = kit.addPluginEffect(drum, {"fx.vst3", "id", "fx"});
        const int send = kit.addSend();
        kit.setSend(drum, send, 0.5);
        check(kit.splitDrums(drum, {{"kick", {36}}, {"snare", {38}}}) && kit.tracks().size() == 2, "split into two");
        const Track& kick = kit.tracks()[0];
        const Track& snare = kit.tracks()[1];
        check(kick.inserts.size() == 1 && snare.inserts.size() == 1 && kick.inserts[0].id != snare.inserts[0].id &&
                  kick.inserts[0].id != effect && kick.sends.at(send) == 0.5 && snare.sends.at(send) == 0.5,
              "parts keep their effects and sends");
    }
    fs::remove_all(folder);
}
