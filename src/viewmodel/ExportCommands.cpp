// 音の書き出し: 画面の指定を受けて ExportJob を作り、tick のたびに少しずつ進める
#include <algorithm>
#include <chrono>

#include "../core/PathText.h"
#include "MainViewModel.h"

using nlohmann::json;

namespace dropa {
namespace {
constexpr auto kSlice = std::chrono::milliseconds(25);  // tick 1回で進める長さ
long long now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}  // namespace

// {"format", "quality", "split", "container", "pattern", "center", "songFolder", "folder", "names": {id: 名前}}
void MainViewModel::startExport(const json& r) {
    if (export_) return;
    stopPlayback();
    ExportOptions options;
    options.format = r.value("format", "wav24");
    options.quality = r.value("quality", 0.6);
    options.split = r.value("split", false);
    options.container = r.value("container", "folder");
    options.pattern = r.value("pattern", "{song}_{track}");
    options.center = r.value("center", false);
    options.dry = r.value("dry", false);
    options.songFolder = r.value("songFolder", true);
    const std::string folder = r.value("folder", "");
    options.folder = folder.empty() ? exportFolder_ : fromUtf8(folder);
    options.song = project_->name;
    const json names = r.value("names", json::object());
    for (const auto& [id, name] : names.items()) options.names[std::stoi(id)] = name.get<std::string>();
    options.rate = audio_.rate();

    // 差し込み音源は、先読み用の方を借りる(画面の音源には触らない)
    refreshReaders();
    audio_.pauseReading();
    Instruments instruments;
    exportAfter_ = 0;
    for (const auto& [id, loaded] : loaded_) {
        if (loaded.ok && !loaded.reader) return publishExport("plugin");
        instruments[id] = loaded.reader ? loaded.reader : loaded.instrument;
        exportAfter_ = (std::max)(exportAfter_, loaded.readyAt);  // 音色を読み終えるまで待つ
    }
    EffectPlugins effects;
    if (!options.dry && !exportEffects(effects)) return publishExport("plugin");
    if (options.folder.empty()) return publishExport("write");
    export_ = std::make_unique<ExportJob>(*project_, std::move(options), std::move(instruments), writers_, std::move(effects));
    if (export_->done()) return endExport();
    publishExport();
}

void MainViewModel::stepExport() {
    if (now() >= exportAfter_) export_->step(kSlice);
    if (export_->done()) return endExport();
    publishExport();
}

void MainViewModel::endExport() {
    const std::string error = export_->error();
    if (error.empty()) publishExport("", export_->result());
    else publishExport(error);
    export_.reset();
    loadAudio();
}

void MainViewModel::cancelExport() {
    if (!export_) return;
    export_->cancel();
    export_.reset();
    publishExport();
    loadAudio();
}

void MainViewModel::publishExport(const std::string& error, const std::filesystem::path& done) {
    const bool running = export_ && error.empty() && done.empty();
    view_.send(json{{"type", "export"}, {"running", running}, {"progress", running ? export_->progress() : 0.0},
                    {"error", error}, {"done", toUtf8(done)}, {"folder", toUtf8(exportFolder_)}}
                   .dump(-1, ' ', false, json::error_handler_t::replace));
}

}  // namespace dropa
