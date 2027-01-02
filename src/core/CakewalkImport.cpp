#include "CakewalkImport.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>

#include "CakewalkReader.h"
#include "Drums.h"
#include "PathText.h"
#include "WavReader.h"

namespace fs = std::filesystem;

namespace dropa::cakewalk {
namespace {

// 名前にドラム音源らしい言葉があれば、ドラムサンプラーで鳴らす
bool looksLikeDrums(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char* word : {"drum", "ドラム"}) {
        if (name.find(word) != std::string::npos) return true;
    }
    return false;
}

// パッドに無い高さは、同じ仲間の楽器へ寄せる(GM の並び。58 と 61〜63 は音源ごとの足し分で、多くはハイハット)
int drumPitch(int pitch) {
    static const std::map<int, int> near{{35, 36}, {40, 38}, {53, 51}, {57, 49}, {59, 51},
                                         {58, 42}, {61, 42}, {62, 42}, {63, 42}};
    const auto found = near.find(pitch);
    return found == near.end() ? pitch : found->second;
}

// 使う長さだけを切り出す
SamplePtr cut(const Sample& whole, const AudioClip& clip, int number) {
    const auto frames = static_cast<std::size_t>(whole.data.size() / whole.channels);
    const auto from = static_cast<std::size_t>(std::min<double>(std::llround(clip.offset * whole.rate), static_cast<double>(frames)));
    const auto count = std::min(frames - from, static_cast<std::size_t>(std::llround(clip.length * whole.rate)));
    if (!count) return nullptr;
    Sample out;
    out.id = "cakewalk-" + std::to_string(number);
    out.name = whole.name;
    out.rate = whole.rate;
    out.channels = whole.channels;
    const auto first = whole.data.begin() + static_cast<std::ptrdiff_t>(from * whole.channels);
    out.data.assign(first, first + static_cast<std::ptrdiff_t>(count * whole.channels));
    return std::make_shared<const Sample>(std::move(out));
}

// プロジェクトの隣の Audio フォルダから録音を探す
fs::path audioFile(const fs::path& project, const std::string& name) {
    return project.parent_path() / "Audio" / fromUtf8(name + ".wav");
}

void putNotes(Project& project, int id, bool drum, const std::vector<MidiNote>& source) {
    if (drum) project.setDrum(id, true);
    std::vector<Note> notes;
    double end = 0.0;
    std::set<std::pair<double, int>> taken;  // 寄せた先で同じ音が重なる分は1つにする
    for (const MidiNote& note : source) {
        Note made{drum ? drumPitch(note.pitch) : note.pitch, static_cast<double>(note.start) / kTicksPerBeat,
                  static_cast<double>(note.length) / kTicksPerBeat};
        made.velocity = note.velocity;
        if (!taken.insert({made.start, made.pitch}).second) continue;
        end = std::max(end, made.start + made.length);
        notes.push_back(made);
    }
    project.setNotes(id, 0.0, end + 1.0, notes);
}

}  // namespace

bool isProjectFile(const fs::path& file) {
    std::string extension = toUtf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".cwp";
}

std::optional<Imported> import(const fs::path& file) {
    const auto song = read(file);
    if (!song) return std::nullopt;
    Imported out;
    Project& project = out.project;
    project.name = toUtf8(file.stem());
    project.setBpm(song->bpm);

    std::map<std::string, SamplePtr> loaded;
    int pieces = 0;
    for (const Track& source : song->tracks) {
        const int id = project.addInstrumentTrack().id;
        project.renameTrack(id, source.name);
        if (!source.clips.empty() && source.notes.empty()) {
            project.setAudioTrack(id);
            for (const AudioClip& clip : source.clips) {
                auto found = loaded.find(clip.name);
                if (found == loaded.end()) found = loaded.emplace(clip.name, readWav(audioFile(file, clip.name), clip.name)).first;
                const SamplePtr piece = found->second ? cut(*found->second, clip, ++pieces) : nullptr;
                const double start = static_cast<double>(clip.start) / kTicksPerBeat;
                if (!piece || !project.addClip(id, {start, piece, nullptr, {}})) out.lostSound = true;
            }
            continue;
        }
        const bool drum = looksLikeDrums(source.name);
        putNotes(project, id, drum, source.notes);
        if (source.hidden.empty()) continue;
        // 削った所の音は捨てずに、すぐ下のミュートしたトラックに置く
        const int spare = project.addInstrumentTrack().id;
        project.renameTrack(spare, source.name + "_hidden");
        putNotes(project, spare, drum, source.hidden);
        project.setChannel(spare, 1.0, 0.0, true, false);
    }
    return out;
}

}  // namespace dropa::cakewalk
