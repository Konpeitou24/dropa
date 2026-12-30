#include "Recorder.h"

#include <algorithm>
#include <cmath>

namespace dropa {

void trimLead(Take& take, double until, double bpm) {
    if (take.start < 0.0 || take.start >= until || take.rate <= 0 || bpm <= 0.0) return;
    const std::size_t frames = take.data.size() / take.channels;
    const std::size_t lead = (std::min)(frames, static_cast<std::size_t>((until - take.start) * 60.0 / bpm * take.rate));
    std::size_t first = lead;
    for (std::size_t i = 0; i < lead * take.channels && first == lead; ++i) {
        if (std::abs(take.data[i]) > 0.03f) first = i / take.channels;
    }
    const std::size_t margin = static_cast<std::size_t>(take.rate / 100);  // 立ち上がりを欠かさない
    const std::size_t cut = first == lead ? lead : first - (std::min)(first, margin);
    take.data.erase(take.data.begin(), take.data.begin() + cut * take.channels);
    take.start += cut * bpm / 60.0 / take.rate;
}

void Recorder::begin(int rate, int channels, long long latency) {
    take_ = {-1.0, rate, channels == 1 ? 1 : 2, {}};
    chunks_.clear();
    chunk_ = static_cast<std::size_t>(rate) * take_.channels;
    size_ = peaked_ = 0;
    skip_ = (std::max)(0LL, latency) * take_.channels;
}

void Recorder::feed(const float* data, std::size_t values, bool sounding, double position) {
    if (!sounding) return;
    if (take_.start < 0.0) {  // 鳴り始め。ここまでに届いていた入力は、曲より前の音
        take_.start = position;
        return;
    }
    const std::size_t skipped = static_cast<std::size_t>((std::min)(skip_, static_cast<long long>(values)));
    skip_ -= static_cast<long long>(skipped);
    const std::size_t limit = chunk_ * kMaxSeconds;
    for (std::size_t i = skipped; i < values && size_ < limit;) {
        if (chunks_.empty() || chunks_.back().size() == chunk_) {
            chunks_.emplace_back();
            chunks_.back().reserve(chunk_);
        }
        std::vector<float>& last = chunks_.back();
        const std::size_t count = (std::min)({values - i, chunk_ - last.size(), limit - size_});
        for (std::size_t k = 0; k < count; ++k) {
            const float v = data[i + k];
            last.push_back(std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f);
        }
        i += count;
        size_ += count;
    }
}

Progress Recorder::progress() {
    Progress out{take_.start, static_cast<double>(size_) / chunk_, {}};
    const std::size_t step = chunk_ / kPeaksPerSecond;
    for (; step > 0 && peaked_ + step <= size_; peaked_ += step) {
        float peak = 0.0f;
        for (std::size_t i = peaked_; i < peaked_ + step; ++i) peak = (std::max)(peak, std::abs(chunks_[i / chunk_][i % chunk_]));
        out.peaks.push_back(static_cast<std::uint8_t>(peak * 255.0f + 0.5f));
    }
    return out;
}

Take Recorder::finish() {
    Take out = std::move(take_);
    out.data.reserve(size_);
    for (const auto& chunk : chunks_) out.data.insert(out.data.end(), chunk.begin(), chunk.end());
    chunks_.clear();
    take_ = {};
    size_ = peaked_ = 0;
    return out;
}

}  // namespace dropa
