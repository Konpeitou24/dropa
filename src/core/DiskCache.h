#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>

#include "Schedule.h"

namespace dropa {

class CachedTrack;

// 先読みした音をディスクに残す。曲のファイルとは別のフォルダーに、中身(ノート・テンポ・音作り)から決まる名前で置く。
// 中身が変われば別の名前になるので、古いものを間違って鳴らすことはない。上限を超えた分は、長く使っていないものから消す
class DiskCache {
public:
    // version はアプリの版。音の作り方が変わった版では、前のキャッシュを使わない
    DiskCache(std::filesystem::path folder, std::string version) : folder_(std::move(folder)), version_(std::move(version)) {}

    void configure(bool everyTrack, std::uint64_t capBytes);  // everyTrack = 速さ優先(false は重いトラックだけ残す)

    std::string key(const CachedTrack& cache);       // 作る側のスレッドから
    void load(const std::string& key, CachedTrack& cache, const std::atomic<bool>& quit);  // 出来ていない小節を読み込む
    // 全部そろったトラックを残す。容量優先で軽いトラックなら残さない。途中でやめたら false
    bool save(const std::string& key, const CachedTrack& cache, const std::atomic<bool>& quit);

    std::uint64_t usage();  // いま使っている大きさ
    void clear();

private:
    static constexpr int kHeavyMillis = 200;  // 作るのにこれ以上かかったトラックは「重い」

    std::filesystem::path fileFor(const std::string& key) const;
    void prune();  // mutex_ を取ってから

    std::filesystem::path folder_;
    std::string version_;
    std::mutex mutex_;  // 消す・並べ替える・名前を付ける時
    std::atomic<bool> everyTrack_{false};
    std::atomic<std::uint64_t> cap_{5ull << 30};
};

}  // namespace dropa
