#include "Exporter.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "PathText.h"
#include "ProjectArchive.h"
#include "Schedule.h"

namespace fs = std::filesystem;

namespace dropa {
namespace {

constexpr double kTail = 2.0;  // 終わりの余韻(秒)
constexpr int kChunk = 2048;

// 同じ名前があれば「名前_1」にする。上書きはしない
fs::path unused(const fs::path& folder, const std::string& stem, const std::string& extension) {
    fs::path path = folder / fromUtf8(stem + extension);
    std::error_code error;
    for (int i = 1; fs::exists(path, error); ++i) path = folder / fromUtf8(stem + "_" + std::to_string(i) + extension);
    return path;
}

bool sounds(const Track& track) { return track.audio ? !track.clips.empty() : !track.notes.empty(); }

double seconds(const Project& project) {
    double end = 0.0;
    for (const PlayNote& n : schedule(project)) {
        double last = n.end * 60.0 / project.bpm;
        if (n.sample && !n.stop && n.sample->rate > 0 && n.sample->channels > 0) {  // 叩きっぱなしの音は、最後まで
            const double whole = static_cast<double>(n.sample->data.size() / n.sample->channels) / n.sample->rate;
            last = (std::max)(last, n.start * 60.0 / project.bpm + whole);
        }
        end = (std::max)(end, last);
    }
    double effects = 0.0;
    const auto add = [&](const std::vector<Effect>& list) {
        double total = 0.0;
        for (const Effect& e : list) total += effectTail(e, project.bpm);
        return total;
    };
    for (const Track& track : project.tracks()) effects = (std::max)(effects, add(track.inserts));
    double returns = 0.0;
    for (const SendBus& s : project.sends) returns = (std::max)(returns, add(s.inserts));
    return end + kTail + effects + returns + add(project.inserts);
}

}  // namespace

std::string fileName(const std::string& text) {
    std::string out;
    for (const char c : text) {
        const bool bad = static_cast<unsigned char>(c) < 32 || std::string("<>:\"/\\|?*").find(c) != std::string::npos;
        out += bad ? '_' : c;
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    if (out.empty()) return "track";
    std::string head = out.substr(0, out.find('.'));  // Windows が使う名前は避ける
    for (char& c : head) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    const bool device = head == "CON" || head == "PRN" || head == "AUX" || head == "NUL" ||
                        (head.size() == 4 && (head.rfind("COM", 0) == 0 || head.rfind("LPT", 0) == 0));
    return device ? "_" + out : out;
}

std::vector<ExportFile> planExport(const Project& project, const ExportOptions& options) {
    std::vector<ExportFile> files;
    const Mix mix = mixdown(project);
    std::set<std::string> used;
    int number = 0;
    bool any = false;
    for (std::size_t i = 0; i < project.tracks().size(); ++i) {
        const Track& track = project.tracks()[i];
        if (!sounds(track) || (mix.channels[i].left == 0.0f && mix.channels[i].right == 0.0f)) continue;
        any = true;
        if (!options.split) continue;
        const auto named = options.names.find(track.id);
        const std::string title = named != options.names.end() ? named->second : track.name;
        const std::string no = (++number < 10 ? "0" : "") + std::to_string(number);
        std::string name = options.pattern;
        for (const auto& [key, value] : {std::pair<std::string, std::string>{"{song}", options.song},
                                         {"{track}", title}, {"{no}", no}}) {
            for (auto at = name.find(key); at != std::string::npos; at = name.find(key, at + value.size())) {
                name.replace(at, key.size(), value);
            }
        }
        name = fileName(name);
        std::string fresh = name;
        for (int n = 1; !used.insert(fresh).second; ++n) fresh = name + "_" + std::to_string(n);
        files.push_back({track.id, fresh});
    }
    if (!options.split && any) files.push_back({0, fileName(options.song)});
    return files;
}

ExportJob::ExportJob(const Project& project, ExportOptions options, Instruments instruments, WriterFactory writers)
    : project_(project), options_(std::move(options)), instruments_(std::move(instruments)), writers_(std::move(writers)) {
    if (options_.center) {  // ドラムのパッドごとの振りも中央へ
        for (const Track& track : project.tracks()) {
            for (const auto& [pitch, mix] : track.padMix) project_.setPadMix(track.id, pitch, {mix.volume, 0.0});
        }
    }
    if (options_.dry) {
        project_.inserts.clear();
        for (const SendBus& s : project.sends) project_.removeSend(s.id);
        for (const Track& track : project.tracks()) project_.restoreInserts(track.id, {});
    }
    files_ = planExport(project_, options_);
    if (files_.empty()) {
        fail("empty");
        return;
    }
    length_ = static_cast<long long>(std::ceil(seconds(project_) * options_.rate));
    std::error_code error;
    directory_ = options_.folder;
    if (options_.songFolder) directory_ /= fromUtf8(fileName(options_.song));
    fs::create_directories(directory_, error);
    if (error) {
        fail("write");
        return;
    }
    if (options_.split && options_.container != "none") {
        const std::string stem = fileName(options_.song) + "_stems";
        if (options_.container == "zip") {
            zip_ = unused(directory_, stem, ".zip");
            directory_ = unused(directory_, ".dropa-export", "");
        } else {
            directory_ = unused(directory_, stem, "");
        }
        if (!fs::create_directory(directory_, error)) {
            fail("write");
            return;
        }
        made_.push_back(directory_);
        result_ = zip_.empty() ? directory_ : zip_;
    }
}

bool ExportJob::open() {
    const ExportFile& file = files_[index_];
    const std::string extension = options_.format == "ogg" ? ".ogg" : ".wav";
    const fs::path path = unused(directory_, file.name, extension);
    writer_ = writers_ ? writers_(path, options_.format, options_.rate, options_.quality) : nullptr;
    if (!writer_) return false;
    made_.push_back(path);
    if (result_.empty()) result_ = options_.split ? directory_ : path;

    Mix mix = mixdown(project_);
    if (file.track) mix.inserts.clear();  // 全体のエフェクトは、分けた音にはかけない(足し直す人の手元で変わるため)
    for (ChannelGain& channel : mix.channels) {
        if (options_.center) channel.left = channel.right = (std::max)(channel.left, channel.right);
        if (file.track && channel.track != file.track) channel.left = channel.right = 0.0f;
    }
    std::vector<PlayNote> notes = schedule(project_);
    Instruments instruments = instruments_;
    if (file.track) {
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const PlayNote& n) { return n.track != file.track; }),
                    notes.end());
        for (auto it = instruments.begin(); it != instruments.end();) {
            if (it->first == file.track) ++it;
            else it = instruments.erase(it);
        }
    }
    player_ = std::make_unique<Player>();
    player_->metronome().setClickEnabled(false);
    player_->setBpm(project_.bpm);
    player_->setInstruments(instruments);
    player_->setNotes(std::move(notes));
    player_->setMix(std::move(mix));
    player_->start(options_.rate);
    float none = 0.0f;
    player_->render(&none, 0, 2);  // 音と音量を受け取らせてから、
    player_->start(options_.rate);  // 頭から始め直す(出だしの音量がなめらかに変わらないように)
    frames_ = 0;
    return true;
}

void ExportJob::step(std::chrono::milliseconds budget) {
    const auto until = std::chrono::steady_clock::now() + budget;
    std::vector<float> block(kChunk * 2);
    while (!done_) {
        if (!writer_ && !open()) return fail("write");
        const int count = static_cast<int>((std::min<long long>)(kChunk, length_ - frames_));
        player_->render(block.data(), count, 2);
        if (!writer_->write(block.data(), count)) return fail("write");
        frames_ += count;
        if (frames_ >= length_) {
            if (!writer_->close()) return fail("write");
            writer_.reset();
            player_.reset();
            frames_ = 0;
            if (++index_ == files_.size()) return finish();
        }
        if (std::chrono::steady_clock::now() >= until) break;
    }
}

void ExportJob::finish() {
    if (!zip_.empty()) {
        if (!archive::pack(directory_, zip_)) return fail("write");
        std::error_code error;
        fs::remove_all(directory_, error);
    }
    made_.clear();
    done_ = true;
}

double ExportJob::progress() const {
    if (files_.empty() || length_ <= 0) return 0.0;
    return (std::min)(1.0, (index_ + static_cast<double>(frames_) / length_) / files_.size());
}

void ExportJob::cancel() {
    writer_.reset();
    player_.reset();
    std::error_code error;
    for (auto it = made_.rbegin(); it != made_.rend(); ++it) fs::remove(*it, error);  // 自分で作ったものだけ
    made_.clear();
    done_ = true;
}

void ExportJob::fail(const char* reason) {
    error_ = reason;
    cancel();
}

}  // namespace dropa
