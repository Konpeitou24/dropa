#include "DiskCache.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "Lookahead.h"

namespace fs = std::filesystem;

namespace dropa {
namespace {

constexpr char kMagic[4] = {'D', 'R', 'P', 'C'};
constexpr float kSilent = 1.0e-7f;

// FNV-1a。同じ中身なら同じ値
struct Hash {
    std::uint64_t value = 1469598103934665603ull;
    void add(const void* data, std::size_t size) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i) value = (value ^ bytes[i]) * 1099511628211ull;
    }
    template <class T>
    void add(const T& item) { add(&item, sizeof(item)); }
};

std::size_t floatsIn(const CachedTrack& cache, int bar) {
    return static_cast<std::size_t>(cache.barStart(bar + 1) - cache.barStart(bar)) * 2;
}

bool isCacheFile(const fs::directory_entry& entry) {
    std::error_code error;
    const auto extension = entry.path().extension();
    return entry.is_regular_file(error) && (extension == ".dcache" || extension == ".tmp");
}

}  // namespace

void DiskCache::configure(bool everyTrack, std::uint64_t capBytes) {
    everyTrack_ = everyTrack;
    cap_ = capBytes;
    std::lock_guard<std::mutex> lock(mutex_);
    prune();
}

std::string DiskCache::key(const CachedTrack& cache) {
    Hash hash;
    hash.add(version_.data(), version_.size());
    hash.add(cache.track());
    hash.add(cache.bpm());
    hash.add(cache.rate());
    std::map<const Sample*, std::uint64_t> samples;  // 同じ音は一度だけ中身を読む
    for (const PlayNote& n : cache.notes()) {
        hash.add(n.start);
        hash.add(n.end);
        hash.add(n.pitch);
        hash.add(n.stop);
        hash.add(n.bass808);
        hash.add(n.guitar);
        if (n.guitar) hash.add(n.string);
        if (n.guitar) hash.add(n.technique), hash.add(n.timing);
        if (n.guitar) hash.add(n.style), hash.add(n.slide);
        if (n.bass808) hash.add(n.knobs808.data(), n.knobs808.size() * sizeof(n.knobs808[0]));
        hash.add(n.velocity);
        hash.add(n.pedal);
        if (n.clip) hash.add(n.clip);
        if (!n.sample) continue;
        const auto [found, fresh] = samples.try_emplace(n.sample.get(), 0);
        if (fresh) {
            Hash content;
            content.add(n.sample->rate);
            content.add(n.sample->channels);
            content.add(n.sample->data.data(), n.sample->data.size() * sizeof(float));
            found->second = content.value;
        }
        hash.add(found->second);
    }
    char name[17];
    std::snprintf(name, sizeof(name), "%016llx", static_cast<unsigned long long>(hash.value));
    return name;
}

fs::path DiskCache::fileFor(const std::string& key) const { return folder_ / (key + ".dcache"); }

void DiskCache::load(const std::string& key, CachedTrack& cache, const std::atomic<bool>& quit) {
    const fs::path file = fileFor(key);
    std::ifstream in(file, std::ios::binary);
    if (!in) return;
    char magic[4];
    std::int32_t bars = 0;
    in.read(magic, sizeof(magic));
    in.read(reinterpret_cast<char*>(&bars), sizeof(bars));
    bool broken = !in || std::memcmp(magic, kMagic, sizeof(magic)) != 0 || bars != cache.bars();
    for (int bar = 0; bar < bars && !broken && !quit; ++bar) {
        std::uint32_t count = 0;
        in.read(reinterpret_cast<char*>(&count), sizeof(count));
        if (!in || (count != 0 && count != floatsIn(cache, bar))) {
            broken = true;
            break;
        }
        CachedTrack::Bar data;
        if (count) {
            auto samples = std::make_shared<std::vector<float>>(count);
            in.read(reinterpret_cast<char*>(samples->data()), static_cast<std::streamsize>(count * sizeof(float)));
            if (!in) {
                broken = true;
                break;
            }
            data = std::move(samples);
        }
        if (!cache.has(bar)) cache.put(bar, std::move(data));
    }
    in.close();
    std::error_code error;
    std::lock_guard<std::mutex> lock(mutex_);
    if (broken) fs::remove(file, error);  // 壊れていたら消して、作り直す
    else fs::last_write_time(file, fs::file_time_type::clock::now(), error);  // 使った時刻(消す順に使う)
}

bool DiskCache::save(const std::string& key, const CachedTrack& cache, const std::atomic<bool>& quit) {
    // 編集で引き継いだ小節は時間に入らないので、作った分から全体を見積もる
    if (!everyTrack_ && cache.millisPerBar() * cache.bars() < kHeavyMillis) return true;
    const fs::path file = fileFor(key);
    std::error_code error;
    if (fs::exists(file, error)) return true;
    fs::create_directories(folder_, error);
    const fs::path temp = folder_ / (key + ".tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        const std::int32_t bars = cache.bars();
        out.write(kMagic, sizeof(kMagic));
        out.write(reinterpret_cast<const char*>(&bars), sizeof(bars));
        for (int bar = 0; bar < bars && out && !quit; ++bar) {
            const CachedTrack::Bar data = cache.bar(bar);
            const bool silent = !data || std::all_of(data->begin(), data->end(),
                                                     [](float v) { return std::abs(v) < kSilent; });
            const std::uint32_t count = silent ? 0 : static_cast<std::uint32_t>(data->size());
            out.write(reinterpret_cast<const char*>(&count), sizeof(count));  // 無音は長さ 0 だけ
            if (count) out.write(reinterpret_cast<const char*>(data->data()), static_cast<std::streamsize>(count * sizeof(float)));
        }
        if (!out || quit) {
            out.close();
            fs::remove(temp, error);
            return !quit;  // 書けなかった(空きが無いなど)時は、何度も試さない
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    fs::rename(temp, file, error);
    if (error) fs::remove(temp, error);
    prune();
    return true;
}

std::uint64_t DiskCache::usage() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::uint64_t total = 0;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder_, error)) {
        if (isCacheFile(entry)) total += entry.file_size(error);
    }
    return total;
}

void DiskCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code error;
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(folder_, error)) {
        if (isCacheFile(entry)) files.push_back(entry.path());
    }
    for (const fs::path& file : files) fs::remove(file, error);
}

void DiskCache::prune() {
    struct File {
        fs::file_time_type used;
        std::uint64_t size;
        fs::path path;
    };
    std::vector<File> files;
    std::uint64_t total = 0;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder_, error)) {
        if (!isCacheFile(entry) || entry.path().extension() != ".dcache") continue;
        files.push_back({entry.last_write_time(error), entry.file_size(error), entry.path()});
        total += files.back().size;
    }
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.used < b.used; });
    for (const File& file : files) {
        if (total <= cap_) break;
        if (fs::remove(file.path, error)) total -= file.size;
    }
}

}  // namespace dropa
