#include "ProjectStore.h"

#include <chrono>
#include <ctime>
#include <fstream>

#include "ProjectArchive.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {
namespace {

constexpr const char* kManifest = "project.json";
constexpr int kFormatVersion = 1;

void writeInto(json& document, const Project& project) {
    document["format"] = "dropa";
    document["version"] = kFormatVersion;
    document["name"] = project.name;
    document["bpm"] = project.bpm;
    document["master"] = project.master;

    // 既存トラックの未知の項目も引き継ぐ
    json tracks = json::array();
    for (const Track& track : project.tracks()) {
        json item = json::object();
        for (const json& old : document.value("tracks", json::array())) {
            if (old.value("id", 0) == track.id) item = old;
        }
        item["id"] = track.id;
        item["name"] = track.name;
        item["type"] = "placeholder";
        json notes = json::array();
        for (const Note& note : track.notes) notes.push_back({note.pitch, note.start, note.length, note.chord});
        item["notes"] = std::move(notes);
        const ChannelStrip& s = track.strip;
        item["mix"] = {{"volume", s.volume}, {"pan", s.pan},       {"mute", s.mute},
                       {"solo", s.solo},     {"column", s.column}, {"row", s.row}};
        item.erase("clips");  // 区画方式の頃の項目
        tracks.push_back(std::move(item));
    }
    document["tracks"] = std::move(tracks);
}

std::optional<Project> readFrom(const json& document) {
    try {
        if (document.at("format") != "dropa" || document.at("version") > kFormatVersion) {
            return std::nullopt;
        }
        Project project;
        project.name = document.at("name").get<std::string>();
        project.setBpm(document.at("bpm").get<double>());
        project.setMaster(document.value("master", 1.0));  // 以前の曲には無い
        for (const json& item : document.at("tracks")) {
            Track track{item.at("id").get<int>(), item.at("name").get<std::string>()};
            const auto add = [&track](const json& n, double offset) {
                track.notes.push_back({n.at(0).get<int>(), offset + n.at(1).get<double>(), n.at(2).get<double>(),
                                       n.size() > 3 ? n.at(3).get<int>() : 0});  // 以前の曲には無い
            };
            for (const json& n : item.value("notes", json::array())) add(n, 0.0);
            for (const json& clip : item.value("clips", json::array())) {  // 区画方式で保存した曲を引き継ぐ
                for (const json& n : clip.at("notes")) add(n, clip.at("start").get<double>());
            }
            if (const auto mix = item.find("mix"); mix != item.end()) {
                track.strip = {mix->value("volume", 1.0), mix->value("pan", 0.0),   mix->value("mute", false),
                               mix->value("solo", false), mix->value("column", -1), mix->value("row", -1)};
            }
            project.restoreTrack(std::move(track));
        }
        return project;
    } catch (const json::exception&) {
        return std::nullopt;  // 壊れたファイル
    }
}

}  // namespace

fs::path ProjectStore::newWorkFolder() const {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return workRoot_ / std::to_string(stamp);
}

std::optional<ProjectInfo> ProjectStore::inspect(const fs::path& file) const {
    const auto text = archive::readText(file, kManifest);
    if (!text) return std::nullopt;
    const json document = json::parse(*text, nullptr, false);
    if (!document.is_object()) return std::nullopt;
    const auto project = readFrom(document);
    if (!project) return std::nullopt;

    ProjectInfo info;
    info.name = project->name;
    info.bpm = project->bpm;
    info.tracks = static_cast<int>(project->tracks().size());
    const auto created = document.find("createdAt");
    if (created != document.end() && created->is_number_integer()) info.createdAt = created->get<std::int64_t>();

    std::error_code error;
    info.size = fs::file_size(file, error);
    if (error) return std::nullopt;
    const auto written = fs::last_write_time(file, error);
    if (!error) {  // ファイル時刻を通常の時刻に直す
        using namespace std::chrono;
        const auto time = system_clock::now() +
                          duration_cast<system_clock::duration>(written - fs::file_time_type::clock::now());
        info.modifiedAt = duration_cast<seconds>(time.time_since_epoch()).count();
    }
    return info;
}

std::optional<Project> ProjectStore::create(const fs::path& file, const Project& project) {
    std::error_code error;
    if (fs::exists(file, error) || error) return std::nullopt;

    close();
    workFolder_ = newWorkFolder();
    fs::create_directories(workFolder_, error);
    file_ = file;
    document_ = json::object();
    document_["createdAt"] = static_cast<std::int64_t>(std::time(nullptr));
    if (error || !save(project)) {
        close();
        return std::nullopt;
    }
    return project;
}

std::optional<Project> ProjectStore::open(const fs::path& file) {
    // 読み込みに成功するまで、今開いているプロジェクトは変えない
    const fs::path folder = newWorkFolder();
    std::error_code error;
    fs::create_directories(folder, error);

    std::optional<Project> project;
    json document;
    if (!error && archive::unpack(file, folder)) {
        std::ifstream in(folder / kManifest, std::ios::binary);
        document = json::parse(in, nullptr, false);
        if (document.is_object()) project = readFrom(document);
    }
    if (!project) {
        fs::remove_all(folder, error);
        return std::nullopt;
    }
    close();
    workFolder_ = folder;
    file_ = file;
    document_ = std::move(document);
    return project;
}

bool ProjectStore::save(const Project& project) {
    if (file_.empty()) return false;
    writeInto(document_, project);
    {
        std::ofstream out(workFolder_ / kManifest, std::ios::binary | std::ios::trunc);
        out << document_.dump(2);
        if (!out.flush()) return false;
    }
    return archive::pack(workFolder_, file_);
}

void ProjectStore::close() {
    std::error_code error;
    if (!workFolder_.empty()) fs::remove_all(workFolder_, error);
    workFolder_.clear();
    file_.clear();
    document_ = json();
}

}  // namespace dropa
