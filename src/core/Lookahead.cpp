#include "Lookahead.h"

#include <functional>
#include <utility>
#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cmath>

#include "DiskCache.h"
#include "Metronome.h"
#include "TrackRenderer.h"

namespace dropa {
namespace {

constexpr double kTail = 30.0;      // 秒。離した後の余韻が残りうる長さの上限
constexpr double kShortTail = 0.1;  // 秒。仮の音と、手で止めたシンバル
constexpr double kPluginTail = 8.0;  // 秒。差し込み音源の余韻(残響まで)
constexpr double kPreRoll = 1.0;     // 秒。差し込み音源を始め直した後、音を頼む前に空回しする長さ
constexpr float kSilent = 1.0e-7f;
constexpr int kFirstBars = 2;              // どのトラックも、先にこれだけ作る
constexpr long long kPatience = 8000;      // ミリ秒。読み込んだ直後の音源が無音の間、待ち直す長さの上限

// その音が鳴り終える拍(長めに見積もる)
double tailEnd(const PlayNote& n, double bpm, bool plugin) {
    const double perSecond = bpm / 60.0;
    if (plugin && !n.sample) return n.end + kPluginTail * perSecond;
    if (n.sample) {
        const double channels = n.sample->channels == 2 ? 2.0 : 1.0;
        const double seconds = n.sample->data.size() / channels / n.sample->rate;
        const double end = n.start + seconds * perSecond;
        return n.stop ? (std::min)(end, n.end + kShortTail * perSecond) : end;
    }
    return n.end + (n.bass808 ? kTail : kShortTail) * perSecond;
}

// beat の時点で鳴っている音が全部入るように、どこから走らせればよいか
double warmFrom(const std::vector<PlayNote>& notes, double beat, double bpm, bool plugin) {
    double from = beat;
    for (auto note = notes.rbegin(); note != notes.rend(); ++note) {
        if (note->start < from && tailEnd(*note, bpm, plugin) > from) from = note->start;
    }
    return from;
}

bool same(const PlayNote& a, const PlayNote& b) {
    return a.start == b.start && a.end == b.end && a.pitch == b.pitch && a.sample == b.sample && a.stop == b.stop &&
           a.bass808 == b.bass808 && a.guitar == b.guitar && a.string == b.string && a.technique == b.technique && a.timing == b.timing && a.style == b.style && a.slide == b.slide && (!a.bass808 || a.knobs808 == b.knobs808) && a.velocity == b.velocity &&
           a.pedal == b.pedal && a.clip == b.clip;
}

// 変わった最初の拍。同じなら -1
double changedFrom(const std::vector<PlayNote>& before, const std::vector<PlayNote>& after) {
    const std::size_t common = (std::min)(before.size(), after.size());
    for (std::size_t i = 0; i < common; ++i) {
        if (!same(before[i], after[i])) return (std::min)(before[i].start, after[i].start);
    }
    if (before.size() > common) return before[common].start;
    if (after.size() > common) return after[common].start;
    return -1.0;
}

}  // namespace

CachedTrack::CachedTrack(int track, double bpm, double rate, std::vector<PlayNote> notes, Reader reader)
    : track_(track), bpm_(bpm), rate_(rate), framesPerBar_(rate * 60.0 / bpm * Metronome::kBeatsPerBar),
      notes_(std::move(notes)), reader_(std::move(reader)) {
    double end = 0.0;
    for (const PlayNote& n : notes_) end = (std::max)(end, tailEnd(n, bpm, reader_.instrument != nullptr));
    const int count = static_cast<int>(std::ceil(end / Metronome::kBeatsPerBar));
    data_.resize(count);
    peaks_.resize(count);
    ready_ = std::make_unique<std::atomic<bool>[]>(count);
    for (int i = 0; i < count; ++i) ready_[i].store(false);
    left_.store(count);
}

long long CachedTrack::frameAt(double beat) const { return std::llround(beat * rate_ * 60.0 / bpm_); }
long long CachedTrack::barStart(int bar) const { return std::llround(bar * framesPerBar_); }

int CachedTrack::barOf(long long frame) const {
    int bar = static_cast<int>(frame / framesPerBar_);
    if (frame < barStart(bar)) --bar;
    else if (frame >= barStart(bar + 1)) ++bar;
    return bar;
}

bool CachedTrack::has(int bar) const { return bar >= bars() || ready_[bar].load(std::memory_order_acquire); }

CachedTrack::Peaks CachedTrack::peaks(int bar) const { return bar < bars() ? peaks_[bar] : nullptr; }

int CachedTrack::readyCount(int from, int count) const {
    int ready = 0;
    for (int bar = from; bar < from + count; ++bar) ready += has(bar) ? 1 : 0;
    return ready;
}

void CachedTrack::add(long long frame, float& left, float& right) const noexcept {
    const int bar = barOf(frame);
    if (bar < 0 || bar >= bars() || !data_[bar]) return;
    const std::size_t at = static_cast<std::size_t>(frame - barStart(bar)) * 2;
    if (at + 1 >= data_[bar]->size()) return;
    left += (*data_[bar])[at];
    right += (*data_[bar])[at + 1];
}

double CachedTrack::millisPerBar() const {
    const int timed = timed_.load();
    return timed > 0 ? static_cast<double>(micros_.load()) / 1000.0 / timed : 0.0;
}

void CachedTrack::reuse(const CachedTrack& old, int barsKept) {
    for (int bar = 0; bar < (std::min)({barsKept, bars(), old.bars()}); ++bar) {
        if (!old.has(bar)) continue;
        data_[bar] = old.data_[bar];
        peaks_[bar] = old.peaks_[bar];
        if (data_[bar]) sounded_ = true;
        ready_[bar].store(true, std::memory_order_release);
        left_.fetch_sub(1, std::memory_order_acq_rel);
    }
}

void CachedTrack::put(int bar, Bar data) {
    if (data) {
        auto peaks = std::make_shared<std::vector<std::uint8_t>>(kPeaksPerBar, std::uint8_t{0});
        const std::size_t frames = data->size() / 2;
        for (std::size_t i = 0; i < frames * 2; ++i) {
            std::uint8_t& peak = (*peaks)[i / 2 * kPeaksPerBar / frames];
            peak = (std::max)(peak, static_cast<std::uint8_t>((std::min)(1.0f, std::abs((*data)[i])) * 255.0f + 0.5f));
        }
        peaks_[bar] = std::move(peaks);
        sounded_ = true;
    }
    data_[bar] = std::move(data);
    ready_[bar].store(true, std::memory_order_release);
    left_.fetch_sub(1, std::memory_order_acq_rel);
}

namespace {

long long now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// この小節で始まる音があるのに無音なら、音源はまだ読み込み中かもしれない(小節の終わり際の音は数えない)
bool stillLoading(const CachedTrack& cache, int bar, double step) {
    // 一度でも鳴った音源は読み込み済み。その後の無音(受け持たない高さの音など)はそのまま受け取る
    if (!cache.reader().instrument || cache.sounded() || now() >= cache.reader().readyAt + kPatience) return false;
    const double from = cache.barStart(bar) * step, to = cache.barStart(bar + 1) * step - 0.5;
    return std::any_of(cache.notes().begin(), cache.notes().end(), [&](const PlayNote& n) {
        return !n.pedal && !n.sample && n.start >= from && n.start < to;
    });
}

// 差し込み音源は、設定を入れた後も裏で音色を読み込んでいる。無音を実時間で処理させながら待ってから作る
void settle(const Reader& reader, const std::atomic<bool>& quit) {
    std::array<float, kBlock> left{}, right{};
    while (!quit && now() < reader.readyAt) {
        reader.instrument->process(nullptr, 0, left.data(), right.data(), kBlock);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// 出来ていない小節を、fromBar から後ろ、次に先頭から、の順に作る。見るのは limit 小節まで
void build(CachedTrack& cache, int fromBar, int limit, const std::atomic<bool>& quit, std::mutex* turn) {
    const double step = cache.bpm() / 60.0 / cache.rate();
    TrackRenderer renderer(cache.track());
    std::array<double, kBlock> positions;
    std::array<float, kBlock> left, right;
    long long frame = 0;
    int next = -1;  // renderer が続けて作れる小節
    // frame から end まで作り、out があれば書き込む。途中でやめたら false
    const auto run = [&](long long end, std::vector<float>* out) {
        while (frame < end) {
            if (quit.load(std::memory_order_relaxed)) return false;
            const int count = static_cast<int>((std::min<long long>)(kBlock, end - frame));
            for (int i = 0; i < count; ++i) positions[i] = (frame + i) * step;
            renderer.render(positions.data(), count, left.data(), right.data());
            if (out) {
                for (int i = 0; i < count; ++i) out->insert(out->end(), {left[i], right[i]});
            }
            frame += count;
        }
        return true;
    };
    const int bars = cache.bars();
    int retries = 2;     // 音源が落ちた時に、起動し直して作り直す回数
    for (int k = 0; k < (std::min)(bars, limit) && !quit; ++k) {
        const int bar = (fromBar + k) % bars;
        if (cache.has(bar)) continue;
        // 同じ音源を並べて動かすと壊れる物があるので、1小節ずつ順番に
        std::unique_lock<std::mutex> mine;
        if (turn) mine = std::unique_lock<std::mutex>(*turn);
        if (bar != next) {  // 飛んだ先: 鳴っている音が始まる所から走らせて、その分は捨てる
            const double warm = warmFrom(cache.notes(), cache.barStart(bar) * step, cache.bpm(),
                                         cache.reader().instrument != nullptr);
            std::vector<PlayNote> notes = cache.notes();
            std::shared_ptr<IInstrument> instrument = cache.reader().instrument;
            renderer.swapInstrument(instrument);
            renderer.start(cache.rate());
            if (cache.reader().instrument) {
                settle(cache.reader(), quit);
                // 始め直した直後は、出だしを消したり取りこぼしたりする音源があるので、空回ししてから
                std::array<float, kBlock> idleLeft{}, idleRight{};
                for (int i = static_cast<int>(kPreRoll * cache.rate() / kBlock); i > 0 && !quit; --i) {
                    cache.reader().instrument->process(nullptr, 0, idleLeft.data(), idleRight.data(), kBlock);
                }
            }
            renderer.swapNotes(notes);
            renderer.seek(warm);
            frame = static_cast<long long>(warm / step);
            if (!run(cache.barStart(bar), nullptr)) break;
        }
        const auto began = std::chrono::steady_clock::now();
        auto data = std::make_shared<std::vector<float>>();
        data->reserve(static_cast<std::size_t>(cache.barStart(bar + 1) - cache.barStart(bar)) * 2);
        if (!run(cache.barStart(bar + 1), data.get())) break;  // 作りかけの小節は捨てる
        // 途中で落ちた分は残さない。始め直せば(reset)起動し直すので、同じ小節からもう一度
        if (cache.reader().instrument && cache.reader().instrument->broken() && retries > 0) {
            --retries;
            --k;
            next = -1;
            continue;
        }
        const bool silent = std::all_of(data->begin(), data->end(), [](float v) { return std::abs(v) < kSilent; });
        // 読み込みが終わっていない音源の無音は「出来た」にせず、少し置いて作り直す。上限を過ぎたら無音のまま進む
        if (silent && stillLoading(cache, bar, step)) {
            for (int i = 0; i < 50 && !quit; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            --k;
            next = -1;
            continue;
        }
        cache.spent(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count());
        cache.put(bar, silent ? nullptr : CachedTrack::Bar(std::move(data)));
        next = bar + 1;
    }
}

using Work = std::vector<std::shared_ptr<CachedTrack>>;

// トラックを手分けして処理する。1つのトラックを同時に2つのスレッドが触ることはない。
// 画面と音声のために、CPU を2つ分は空けておく
template <class Job>
void inParallel(const Work& work, const Job& job, const std::function<void(const char*)>& failed) {
    std::atomic<std::size_t> next{0};
    const auto run = [&] {
        for (std::size_t i = next++; i < work.size(); i = next++) {
            try {
                job(*work[i]);
            } catch (const std::exception& e) {
                failed(e.what());
            } catch (...) {
                failed("unknown exception");
                // メモリ不足など。出来なかった小節は残り、再生側が待ちきれずに止まって知らせる
            }
        }
    };
    const unsigned cores = std::thread::hardware_concurrency();
    const std::size_t helpers = (std::min<std::size_t>)(cores > 3 ? cores - 3 : 0, work.empty() ? 0 : work.size() - 1);
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < helpers; ++i) threads.emplace_back(run);
    run();
    for (std::thread& thread : threads) thread.join();
}

}  // namespace

void Lookahead::fail(const char* what) {
    std::lock_guard<std::mutex> lock(errorMutex_);
    error_ = what;
}

std::string Lookahead::takeError() {
    std::lock_guard<std::mutex> lock(errorMutex_);
    return std::exchange(error_, {});
}

const Lookahead::Tracks& Lookahead::update(std::map<int, std::vector<PlayNote>> notes, double bpm, double rate,
                                           double fromBeat, const Readers& readers) {
    cancel();
    Tracks next;
    for (auto& [track, list] : notes) {
        const auto found = latest_.find(track);
        const CachedTrack* old = found == latest_.end() ? nullptr : found->second.get();
        const auto source = readers.find(track);
        const Reader reader = source == readers.end() ? Reader{} : source->second;
        const bool alike = old && old->bpm() == bpm && old->rate() == rate &&
                           old->reader().instrument == reader.instrument && old->reader().stamp == reader.stamp;
        const double changed = alike ? changedFrom(old->notes(), list) : 0.0;
        if (alike && changed < 0.0) {  // 何も変わっていない
            next[track] = found->second;
            continue;
        }
        auto cache = std::make_shared<CachedTrack>(track, bpm, rate, std::move(list), reader);
        if (reader.instrument) cache->markSaved();  // 音源の中身は名前に出来ないので、ディスクには残さない
        if (alike) cache->reuse(*old, static_cast<int>(std::floor(changed / Metronome::kBeatsPerBar)));
        next[track] = std::move(cache);
    }
    latest_ = std::move(next);
    start(fromBeat);
    return latest_;
}

void Lookahead::resume(double fromBeat) {
    cancel();
    start(fromBeat);
}

void Lookahead::start(double fromBeat) {
    Work work;
    for (const auto& [track, cache] : latest_) {
        if (!cache->complete() || (store_ && !cache->saved())) work.push_back(cache);
    }
    if (work.empty()) return;
    quit_ = false;
    worker_ = std::thread([this, work = std::move(work), fromBeat] {
        if (store_) {  // 前に作って残した分があれば、読み込む
            const auto failed = [this](const char* what) { fail(what); };
            inParallel(work, [this](CachedTrack& cache) {
                if (cache.saved()) return;
                if (cache.key().empty()) cache.setKey(store_->key(cache));
                const bool had = cache.complete();
                if (!had) store_->load(cache.key(), cache, quit_);
            }, failed);
        }
        std::map<std::string, std::mutex> turns;
        for (const auto& cache : work) {
            if (!cache->reader().plugin.empty()) turns[cache->reader().plugin];
        }
        // 先に、どのトラックも再生位置の近くをそろえてから、残りを作る
        for (const int limit : {kFirstBars, INT_MAX}) {
            inParallel(work, [&](CachedTrack& cache) {
                if (cache.complete()) return;
                const int from = (std::max)(0, cache.barOf(cache.frameAt(fromBeat))) % cache.bars();
                const auto turn = turns.find(cache.reader().plugin);
                build(cache, from, limit, quit_, turn == turns.end() ? nullptr : &turn->second);
            }, [this](const char* what) { fail(what); });
        }
        if (!store_) return;
        std::unique_lock<std::mutex> lock(sleepMutex_);  // 手が空いてから書き出す
        if (sleep_.wait_for(lock, std::chrono::milliseconds(saveDelay_), [this] { return quit_.load(); })) return;
        lock.unlock();
        for (const auto& cache : work) {
            if (quit_) return;
            if (cache->saved() || !cache->complete()) continue;
            if (store_->save(cache->key(), *cache, quit_)) cache->markSaved();
        }
    });
}

void Lookahead::cancel() {
    {
        std::lock_guard<std::mutex> lock(sleepMutex_);
        quit_ = true;
    }
    sleep_.notify_all();
    if (worker_.joinable()) worker_.join();
    quit_ = false;
}

void Lookahead::wait() {
    if (worker_.joinable()) worker_.join();
}

}  // namespace dropa
