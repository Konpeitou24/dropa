#include "Lookahead.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

#include "Metronome.h"
#include "TrackRenderer.h"

namespace dropa {
namespace {

constexpr double kTail = 30.0;      // 秒。離した後の余韻が残りうる長さの上限
constexpr double kShortTail = 0.1;  // 秒。仮の音と、手で止めたシンバル
constexpr float kSilent = 1.0e-7f;

// その音が鳴り終える拍(長めに見積もる)
double tailEnd(const PlayNote& n, double bpm) {
    const double perSecond = bpm / 60.0;
    if (n.sample) {
        const double channels = n.sample->channels == 2 ? 2.0 : 1.0;
        const double seconds = n.sample->data.size() / channels / n.sample->rate;
        const double end = n.start + seconds * perSecond;
        return n.stop ? (std::min)(end, n.end + kShortTail * perSecond) : end;
    }
    return n.end + (n.bass808 ? kTail : kShortTail) * perSecond;
}

// beat の時点で鳴っている音が全部入るように、どこから走らせればよいか
double warmFrom(const std::vector<PlayNote>& notes, double beat, double bpm) {
    double from = beat;
    for (auto note = notes.rbegin(); note != notes.rend(); ++note) {
        if (note->start < from && tailEnd(*note, bpm) > from) from = note->start;
    }
    return from;
}

bool same(const PlayNote& a, const PlayNote& b) {
    return a.start == b.start && a.end == b.end && a.pitch == b.pitch && a.sample == b.sample && a.stop == b.stop &&
           a.bass808 == b.bass808 && (!a.bass808 || a.knobs808 == b.knobs808) && a.velocity == b.velocity &&
           a.pedal == b.pedal;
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

CachedTrack::CachedTrack(int track, double bpm, double rate, std::vector<PlayNote> notes)
    : track_(track), bpm_(bpm), rate_(rate), framesPerBar_(rate * 60.0 / bpm * Metronome::kBeatsPerBar),
      notes_(std::move(notes)) {
    double end = 0.0;
    for (const PlayNote& n : notes_) end = (std::max)(end, tailEnd(n, bpm));
    const int count = static_cast<int>(std::ceil(end / Metronome::kBeatsPerBar));
    data_.resize(count);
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

void CachedTrack::reuse(const CachedTrack& old, int barsKept) {
    for (int bar = 0; bar < (std::min)({barsKept, bars(), old.bars()}); ++bar) {
        if (old.has(bar)) put(bar, old.data_[bar]);
    }
}

void CachedTrack::put(int bar, Bar data) {
    data_[bar] = std::move(data);
    ready_[bar].store(true, std::memory_order_release);
    left_.fetch_sub(1, std::memory_order_acq_rel);
}

namespace {

// 出来ていない小節を、fromBar から後ろ、次に先頭から、の順に作る
void build(CachedTrack& cache, int fromBar, const std::atomic<bool>& quit) {
    const auto began = std::chrono::steady_clock::now();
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
    for (int k = 0; k < bars && !quit; ++k) {
        const int bar = (fromBar + k) % bars;
        if (cache.has(bar)) continue;
        if (bar != next) {  // 飛んだ先: 鳴っている音が始まる所から走らせて、その分は捨てる
            const double warm = warmFrom(cache.notes(), cache.barStart(bar) * step, cache.bpm());
            std::vector<PlayNote> notes = cache.notes();
            renderer.start(cache.rate());
            renderer.swapNotes(notes);
            renderer.seek(warm);
            frame = static_cast<long long>(warm / step);
            if (!run(cache.barStart(bar), nullptr)) break;
        }
        auto data = std::make_shared<std::vector<float>>();
        data->reserve(static_cast<std::size_t>(cache.barStart(bar + 1) - cache.barStart(bar)) * 2);
        if (!run(cache.barStart(bar + 1), data.get())) break;  // 作りかけの小節は捨てる
        const bool silent = std::all_of(data->begin(), data->end(), [](float v) { return std::abs(v) < kSilent; });
        cache.put(bar, silent ? nullptr : CachedTrack::Bar(std::move(data)));
        next = bar + 1;
    }
    cache.spent(static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count()));
}

}  // namespace

std::shared_ptr<CachedTrack> Lookahead::update(int track, std::vector<PlayNote> notes, double bpm, double rate,
                                               double fromBeat) {
    cancel();
    const bool alike = latest_ && latest_->track() == track && latest_->bpm() == bpm && latest_->rate() == rate;
    const double changed = alike ? changedFrom(latest_->notes(), notes) : 0.0;
    if (alike && changed < 0.0) {  // 何も変わっていない
        resume(fromBeat);
        return latest_;
    }
    auto cache = std::make_shared<CachedTrack>(track, bpm, rate, std::move(notes));
    if (alike) cache->reuse(*latest_, static_cast<int>(std::floor(changed / Metronome::kBeatsPerBar)));
    start(cache, fromBeat);
    return cache;
}

void Lookahead::resume(double fromBeat) {
    cancel();
    if (latest_ && !latest_->complete()) start(latest_, fromBeat);
}

void Lookahead::start(std::shared_ptr<CachedTrack> cache, double fromBeat) {
    latest_ = cache;
    quit_ = false;
    const int fromBar = cache->bars() ? (std::max)(0, cache->barOf(cache->frameAt(fromBeat))) % cache->bars() : 0;
    worker_ = std::thread([this, cache, fromBar] { build(*cache, fromBar, quit_); });
}

void Lookahead::cancel() {
    quit_ = true;
    if (worker_.joinable()) worker_.join();
    quit_ = false;
}

void Lookahead::clear() {
    cancel();
    latest_.reset();
}

void Lookahead::wait() {
    if (worker_.joinable()) worker_.join();
}

}  // namespace dropa
