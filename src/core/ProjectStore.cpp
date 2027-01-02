#include "ProjectStore.h"

#include "Alive.h"

#include <chrono>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <random>
#include <set>

#include "Base64.h"
#include "PathText.h"
#include "ProjectArchive.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {
namespace {

constexpr const char* kManifest = "project.json";
constexpr int kFormatVersion = 1;
constexpr const char* kSamples = "samples";
constexpr std::uintmax_t kMaxSampleBytes = 48000 * 2 * 60 * sizeof(float);  // 1つ60秒まで
constexpr std::uintmax_t kMaxClipBytes = 192000 * 2 * 600 * sizeof(float);  // 48kHz なら40分。読み込む曲は30分まで

// ファイル名に使うので、英数字と - だけを許す
bool isSampleId(const std::string& id) {
    return !id.empty() && id.size() <= 64 &&
           std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) || c == '-'; });
}

fs::path samplePath(const fs::path& folder, const std::string& id) { return folder / kSamples / (id + ".f32"); }

// 読み込んだ音は曲の中に入れるので、元のファイルが無くなっても鳴る
bool writeSamples(const fs::path& folder, const Project& project, const std::set<std::string>& lost) {
    std::error_code error;
    std::vector<fs::path> used;
    for (const Track& track : project.tracks()) {
        std::vector<SamplePtr> held;
        for (const auto& [pitch, sample] : track.pads) held.push_back(sample);
        for (const Clip& clip : track.clips) held.push_back(clip.source ? clip.source : clip.sample);
        for (const SamplePtr& sample : held) {
            alive();
            const fs::path path = samplePath(folder, sample->id);
            used.push_back(path);
            const auto bytes = sample->data.size() * sizeof(float);
            if (fs::exists(path, error) && fs::file_size(path, error) == bytes) continue;
            fs::create_directories(path.parent_path(), error);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(sample->data.data()), static_cast<std::streamsize>(bytes));
            if (!out.flush()) return false;
        }
    }
    // 使わなくなった音は曲から外す(元に戻した時は、持っている中身から書き直す)
    std::vector<fs::path> unused;
    for (fs::directory_iterator it(folder / kSamples, error), end; !error && it != end; it.increment(error)) {
        // 自分で作った形式だけを片付ける(知らないファイルは残す)
        if (lost.count(it->path().stem().string())) continue;  // 読めなかった音は消さない
        if (it->path().extension() == ".f32" && std::find(used.begin(), used.end(), it->path()) == used.end()) unused.push_back(it->path());
    }
    for (const fs::path& path : unused) fs::remove(path, error);
    return true;
}

SamplePtr readSample(const fs::path& folder, const json& item, std::uintmax_t limit = kMaxSampleBytes) {
    Sample sample;
    sample.id = item.value("id", "");
    sample.name = item.value("name", "");
    sample.rate = item.value("rate", 48000);
    sample.channels = item.value("channels", 1) == 2 ? 2 : 1;
    if (!isSampleId(sample.id) || sample.rate < 8000 || sample.rate > 192000) return nullptr;
    std::error_code error;
    const fs::path path = samplePath(folder, sample.id);
    const auto bytes = fs::file_size(path, error);
    if (error || bytes == 0 || bytes > limit) return nullptr;
    sample.data.resize(static_cast<std::size_t>(bytes / sizeof(float)));
    std::ifstream in(path, std::ios::binary);
    in.read(reinterpret_cast<char*>(sample.data.data()), static_cast<std::streamsize>(sample.data.size() * sizeof(float)));
    if (!in) return nullptr;
    return std::make_shared<const Sample>(std::move(sample));
}

json pluginToJson(const PluginRef& p) {
    const auto text = [](const std::shared_ptr<const std::string>& b) {
        return b ? encodeBase64(reinterpret_cast<const unsigned char*>(b->data()), b->size()) : std::string();
    };
    return {{"path", p.path}, {"id", p.classId}, {"name", p.name}, {"component", text(p.component)},
            {"controller", text(p.controller)}};
}

PluginRef pluginFromJson(const json& saved) {
    const auto bytes = [&saved](const char* key) {
        const std::vector<unsigned char> raw = decodeBase64(saved.value(key, ""));
        return std::make_shared<const std::string>(raw.begin(), raw.end());
    };
    return {saved.value("path", ""), saved.value("id", ""), saved.value("name", ""), bytes("component"), bytes("controller")};
}

json effectsToJson(const std::vector<Effect>& effects) {
    json list = json::array();
    for (const Effect& e : effects) {
        list.push_back({{"id", e.id}, {"type", "vst3"}, {"on", e.on}, {"plugin", pluginToJson(*e.plugin)}});
    }
    return list;
}

std::vector<Effect> effectsFromJson(const json& list) {
    std::vector<Effect> effects;
    for (const json& item : list) {
        Effect e{item.value("id", 0), item.value("on", true), nullptr};
        const std::string type = item.value("type", "");
        if (type == "vst3" && item.contains("plugin")) {
            PluginRef plugin = pluginFromJson(item.at("plugin"));
            plugin.effect = true;
            e.plugin = std::make_shared<const PluginRef>(std::move(plugin));
        } else if (type == "gain") {  // 内蔵だった頃の曲は、同梱の VST3 に引き継ぐ
            const json values = item.value("values", json::array());
            e.plugin = std::make_shared<const PluginRef>(gainPlugin(values.empty() ? 0.5 : values.at(0).get<double>()));
        }
        if (e.id <= 0 || !e.plugin) continue;  // 知らない種類は読み飛ばす
        effects.push_back(std::move(e));
    }
    return effects;
}

void writeInto(json& document, const Project& project, const std::set<std::string>& lost) {
    document["format"] = "dropa";
    document["version"] = kFormatVersion;
    document["name"] = project.name;
    document["bpm"] = project.bpm;
    document["master"] = project.master;
    json transposes = json::array();
    for (const Transpose& t : project.transposes()) transposes.push_back({t.beat, t.semitones});
    document["transpose"] = std::move(transposes);
    document["inserts"] = effectsToJson(project.inserts);
    json buses = json::array();
    for (const SendBus& s : project.sends) buses.push_back({{"id", s.id}, {"level", s.level}, {"inserts", effectsToJson(s.inserts)}});
    document["sends"] = std::move(buses);

    // 既存トラックの未知の項目も引き継ぐ
    json tracks = json::array();
    for (const Track& track : project.tracks()) {
        json item = json::object();
        for (const json& old : document.value("tracks", json::array())) {
            if (old.value("id", 0) == track.id) item = old;
        }
        item["id"] = track.id;
        item["name"] = track.name;
        item["number"] = track.number;
        item["type"] = track.automation ? "automation" : track.audio ? "audio" : track.drum ? "drum" : track.bass808 ? "808" : track.guitar ? "guitar" : track.plugin ? "vst3" : "placeholder";
        item.erase("plugin");
        if (track.plugin) item["plugin"] = pluginToJson(*track.plugin);
        item["knobs808"] = track.knobs808;
        item["knobsGuitar"] = track.knobsGuitar;
        json pads = json::object();
        for (const auto& [pitch, sample] : track.pads) {
            pads[std::to_string(pitch)] = {{"id", sample->id}, {"name", sample->name},
                                           {"rate", sample->rate}, {"channels", sample->channels}};
        }
        const json had = item.value("pads", json::object());  // items() は元が生きている間だけ使える
        for (const auto& [pitch, old] : had.items()) {
            if (lost.count(old.value("id", "")) && !pads.contains(pitch)) pads[pitch] = old;
        }
        item["pads"] = std::move(pads);
        item["rows"] = track.rows;
        json names = json::object();
        for (const auto& [pitch, name] : track.padNames) names[std::to_string(pitch)] = name;
        item["padNames"] = std::move(names);
        json shapes = json::object();
        for (const auto& [pitch, knobs] : track.padKnobs) shapes[std::to_string(pitch)] = knobs;
        item["padShape"] = std::move(shapes);
        json mixes = json::object();
        for (const auto& [pitch, mix] : track.padMix) mixes[std::to_string(pitch)] = {mix.volume, mix.pan};
        item["padMix"] = std::move(mixes);
        item["inserts"] = effectsToJson(track.inserts);
        json amounts = json::object();
        for (const auto& [id, amount] : track.sends) amounts[std::to_string(id)] = amount;
        item["sends"] = std::move(amounts);
        json points = json::array();
        for (const AutoPoint& point : track.points) points.push_back({point.beat, point.value});
        item["points"] = std::move(points);
        item["output"] = track.output;
        item["resonator"] = track.resonator;
        item["swing"] = track.swing;
        const json before = item.value("audio", json::array());
        item.erase("audio");
        for (const json& old : before) {
            if (lost.count(old.value("id", ""))) item["audio"].push_back(old);
        }
        for (const Clip& clip : track.clips) {
            const Sample& kept = clip.source ? *clip.source : *clip.sample;  // 直す前の音を残す
            json tunes = json::array();
            for (const Tune& t : clip.tunes) tunes.push_back({t.note, t.shift, t.correct, t.flat, t.key, t.smooth});
            item["audio"].push_back({{"start", clip.start}, {"id", kept.id}, {"rate", kept.rate}, {"channels", kept.channels},
                                     {"tune", tunes}});
        }
        json notes = json::array();
        for (const Note& note : track.notes) notes.push_back({note.pitch, note.start, note.length, note.chord, note.velocity, note.technique});
        item["notes"] = std::move(notes);
        const ChannelStrip& s = track.strip;
        item["mix"] = {{"volume", s.volume}, {"pan", s.pan},       {"mute", s.mute},
                       {"solo", s.solo},     {"column", s.column}, {"row", s.row}};
        item.erase("clips");  // 区画方式の頃の項目
        tracks.push_back(std::move(item));
    }
    document["tracks"] = std::move(tracks);
}

// folder が空なら、音は読まない(一覧に出すための読み込み)
std::optional<Project> readFrom(const json& document, const fs::path& folder = {}, std::set<std::string>* lost = nullptr) {
    try {
        if (document.at("format") != "dropa" || document.at("version") > kFormatVersion) {
            return std::nullopt;
        }
        Project project;
        document.at("name").get<std::string>();  // 無ければ壊れたファイル。名前はファイル名を使う
        project.setBpm(document.at("bpm").get<double>());
        project.setMaster(document.value("master", 1.0));  // 以前の曲には無い
        std::vector<Transpose> transposes;
        for (const json& t : document.value("transpose", json::array())) {  // 以前の曲には無い
            transposes.push_back({t.at(0).get<double>(), t.at(1).get<int>()});
        }
        project.setTransposes(std::move(transposes));
        project.restoreInserts(0, effectsFromJson(document.value("inserts", json::array())));  // 以前の曲には無い
        for (const json& s : document.value("sends", json::array())) {
            project.restoreSend({s.value("id", 0), s.value("level", 1.0), effectsFromJson(s.value("inserts", json::array()))});
        }
        for (const json& item : document.at("tracks")) {
            Track track{item.at("id").get<int>(), item.at("name").get<std::string>()};
            track.number = item.value("number", 0);  // 以前の曲には無い
            const auto add = [&track](const json& n, double offset) {
                track.notes.push_back({n.at(0).get<int>(), offset + n.at(1).get<double>(), n.at(2).get<double>(),
                                       n.size() > 3 ? n.at(3).get<int>() : 0,  // 以前の曲には無い
                                       std::clamp(n.size() > 4 ? n.at(4).get<int>() : kDefaultVelocity, 1, 127),
                                       std::clamp(n.size() > 5 ? n.at(5).get<int>() : 0, 0, 7)});
            };
            for (const json& n : item.value("notes", json::array())) add(n, 0.0);
            for (const json& clip : item.value("clips", json::array())) {  // 区画方式で保存した曲を引き継ぐ
                for (const json& n : clip.at("notes")) add(n, clip.at("start").get<double>());
            }
            if (const auto mix = item.find("mix"); mix != item.end()) {
                track.strip = {mix->value("volume", 1.0), mix->value("pan", 0.0),   mix->value("mute", false),
                               mix->value("solo", false), mix->value("column", -1), mix->value("row", -1)};
            }
            track.audio = item.value("type", "") == "audio";
            track.automation = item.value("type", "") == "automation";
            track.output = item.value("output", 0);  // 以前の曲には無い
            for (const json& point : item.value("points", json::array())) {
                track.points.push_back({point.at(0).get<double>(), std::clamp(point.at(1).get<double>(), 0.0, 2.0)});
            }
            for (const json& saved : item.value("audio", json::array())) {  // 以前の曲には無い
                if (folder.empty()) break;
                alive();  // 音を読んで整える分は、1つごとに時間がかかる
                if (auto sample = readSample(folder, saved, kMaxClipBytes)) {
                    Clip clip{std::max(0.0, saved.value("start", 0.0)), std::move(sample), nullptr, {}};
                    std::vector<Tune> tunes;
                    for (const json& t : saved.value("tune", json::array())) {
                        tunes.push_back({t.at(0).get<int>(), t.at(1).get<float>(), t.at(2).get<float>(), t.at(3).get<float>(), t.at(4).get<int>(),
                                         t.size() > 5 ? t.at(5).get<float>() : 0.0f});  // 以前の曲には無い
                    }
                    applyTunes(clip, std::move(tunes));
                    track.clips.push_back(std::move(clip));
                } else if (lost) {
                    lost->insert(saved.value("id", ""));
                }
            }
            track.drum = item.value("type", "") == "drum";
            track.bass808 = item.value("type", "") == "808";
            track.guitar = item.value("type", "") == "guitar";
            if (const auto knobs = item.find("knobsGuitar"); knobs != item.end()) {
                for (std::size_t i = 0; i < knobs->size() && i < track.knobsGuitar.size(); ++i) {
                    track.knobsGuitar[i] = std::clamp(knobs->at(i).get<double>(), 0.0, 1.0);
                }
            }
            if (const auto saved = item.find("plugin"); saved != item.end() && item.value("type", "") == "vst3") {
                track.plugin = pluginFromJson(*saved);
            }
            if (const auto knobs = item.find("knobs808"); knobs != item.end()) {  // 以前の曲には無い
                for (std::size_t i = 0; i < knobs->size() && i < track.knobs808.size(); ++i) {
                    track.knobs808[i] = std::clamp(knobs->at(i).get<double>(), 0.0, 1.0);
                }
            }
            track.rows = item.value("rows", std::vector<int>{});  // 以前の曲には無い
            const json names = item.value("padNames", json::object());
            for (const auto& entry : names.items()) track.padNames[std::atoi(entry.key().c_str())] = entry.value().get<std::string>();
            const json mixes = item.value("padMix", json::object());
            for (const auto& entry : mixes.items()) {
                track.padMix[std::atoi(entry.key().c_str())] = {std::clamp(entry.value().at(0).get<double>(), 0.0, 2.0), std::clamp(entry.value().at(1).get<double>(), -1.0, 1.0)};
            }
            const json shapes = item.value("padShape", json::object());  // 以前の曲には無い
            for (const auto& entry : shapes.items()) {
                PadKnobs values = kFlatKnobs;
                for (std::size_t i = 0; i < entry.value().size() && i < values.size(); ++i) {
                    values[i] = std::clamp(entry.value().at(i).get<double>(), 0.0, 1.0);
                }
                track.padKnobs[std::atoi(entry.key().c_str())] = values;
            }
            track.swing = std::clamp(item.value("swing", 0.0), 0.0, 1.0);
            if (const auto saved = item.find("resonator"); saved != item.end()) {
                for (std::size_t i = 0; i < saved->size() && i < track.resonator.size(); ++i) {
                    track.resonator[i] = std::clamp(saved->at(i).get<double>(), 0.0, 1.0);
                }
            }
            const json pads = item.value("pads", json::object());
            for (const auto& pad : pads.items()) {
                const int pitch = std::atoi(pad.key().c_str());
                if (folder.empty() || pitch < 0 || pitch > 127) continue;
                alive();
                if (auto sample = readSample(folder, pad.value())) track.pads[pitch] = std::move(sample);
                else if (lost) lost->insert(pad.value().value("id", ""));
            }
            const int restored = track.id;
            project.restoreTrack(std::move(track));
            project.restoreInserts(restored, effectsFromJson(item.value("inserts", json::array())));
            const json amounts = item.value("sends", json::object());
            for (const auto& [id, amount] : amounts.items()) {
                project.setSend(restored, std::stoi(id), amount.get<double>());  // 無い送り先は捨てる
            }
        }
        return project;
    } catch (const json::exception&) {
        return std::nullopt;  // 壊れたファイル
    }
}

}  // namespace

fs::path ProjectStore::newWorkFolder() const {
    // 再起動しても重ならないように、時刻と乱数で名前を作る
    const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    return workRoot_ / (std::to_string(stamp) + "-" + std::to_string(std::random_device{}()));
}

// 落ちた時に残った作業フォルダを片付ける。ほかの Dropa が使っている分を避けて、古い物だけ消す
void ProjectStore::removeStale() const {
    std::error_code error;
    std::vector<fs::path> stale;
    const auto limit = fs::file_time_type::clock::now() - std::chrono::hours(24 * 14);
    for (fs::directory_iterator it(workRoot_, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        const fs::path manifest = it->path() / kManifest;
        const auto written = fs::last_write_time(fs::exists(manifest, ignored) ? manifest : it->path(), ignored);
        if (!ignored && written < limit) stale.push_back(it->path());
    }
    for (const fs::path& folder : stale) fs::remove_all(folder, error);
}

std::optional<ProjectInfo> ProjectStore::inspect(const fs::path& file) const {
    const auto text = archive::readText(file, kManifest);
    if (!text) return std::nullopt;
    const json document = json::parse(*text, nullptr, false);
    if (!document.is_object()) return std::nullopt;
    const auto project = readFrom(document);
    if (!project) return std::nullopt;

    ProjectInfo info;
    info.name = toUtf8(file.stem());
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
    std::set<std::string> lost;
    json document;
    if (!error && archive::unpack(file, folder)) {
        std::ifstream in(folder / kManifest, std::ios::binary);
        document = json::parse(in, nullptr, false);
        if (document.is_object()) project = readFrom(document, folder, &lost);
    }
    if (!project) {
        fs::remove_all(folder, error);
        return std::nullopt;
    }
    close();
    project->name = toUtf8(file.stem());  // 写したり名前を変えたりした曲も、ファイル名で分かるように
    workFolder_ = folder;
    file_ = file;
    document_ = std::move(document);
    lost_ = std::move(lost);
    return project;
}

bool ProjectStore::save(const Project& project) {
    if (file_.empty()) return false;
    writeInto(document_, project, lost_);
    if (!writeSamples(workFolder_, project, lost_)) return false;
    {
        std::ofstream out(workFolder_ / kManifest, std::ios::binary | std::ios::trunc);
        out << document_.dump(2);
        if (!out.flush()) return false;
    }
    return archive::pack(workFolder_, file_);
}

std::optional<std::vector<int>> ProjectStore::peek() const {
    const auto view = document_.find("view");
    if (view == document_.end() || !view->is_object()) return std::nullopt;
    const auto list = view->find("peek");
    if (list == view->end() || !list->is_array()) return std::nullopt;
    std::vector<int> tracks;
    for (const json& id : *list) {
        if (id.is_number_integer()) tracks.push_back(id.get<int>());
    }
    return tracks;
}

void ProjectStore::close() {
    std::error_code error;
    if (!workFolder_.empty()) fs::remove_all(workFolder_, error);
    workFolder_.clear();
    file_.clear();
    lost_.clear();
    document_ = json();
}

}  // namespace dropa
