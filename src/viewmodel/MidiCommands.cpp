// 範囲を MIDI ファイルにしてコピーする。コピーされた MIDI ファイルは、貼り付けられる形で画面へ渡す
#include <algorithm>
#include <cmath>

#include "../core/MidiFile.h"
#include "../core/PathText.h"
#include "MainViewModel.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {

void MainViewModel::copyMidi(const json& request) {
    const double from = request.at("from").get<double>(), to = request.at("to").get<double>();
    std::vector<midi::Part> parts;
    for (const int id : request.at("tracks").get<std::vector<int>>()) {
        for (const Track& track : project_->tracks()) {
            if (track.id != id) continue;
            midi::Part part{track.name, track.drum, {}};
            for (Note note : track.notes) {
                if (note.start < from || note.start >= to) continue;
                // 鳴っている高さで書き出す
                if (!track.drum && !track.guitar) note.pitch += project_->transposeAt(note.start);
                note.start -= from;
                part.notes.push_back(note);
            }
            parts.push_back(std::move(part));
        }
    }
    std::error_code error;
    const fs::path folder = fs::temp_directory_path(error) / "Dropa" / "MIDI";
    fs::create_directories(folder, error);
    const fs::path file = folder / fromUtf8((project_->name.empty() ? std::string("Dropa") : project_->name) + ".mid");
    if (!clipboardPut || !midi::save(file, project_->bpm, parts) || !clipboardPut(file)) publishError("copyMidi");
}

void MainViewModel::publishClipboardMidi() {
    if (!clipboardMidi) return;
    const fs::path file = clipboardMidi();
    if (file.empty()) return;
    const auto parts = midi::load(file);
    if (!parts) return;
    double end = 0.0;
    json rows = json::array();
    for (const midi::Part& part : *parts) {
        json row = json::array();
        for (const Note& note : part.notes) {
            row.push_back({note.pitch, note.start, note.length, 0, note.velocity});
            end = std::max(end, note.start + note.length);
        }
        rows.push_back(std::move(row));
    }
    view_.send(json{{"type", "midiClipboard"}, {"span", std::ceil(end / 4.0 - 1e-6) * 4.0}, {"rows", std::move(rows)}}.dump());
}

}  // namespace dropa
