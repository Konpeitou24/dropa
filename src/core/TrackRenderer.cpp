#include "TrackRenderer.h"

#include <algorithm>
#include <cmath>

#include "Drums.h"

namespace dropa {
namespace {

constexpr double kTau = 6.283185307179586;
constexpr double kAttack = 0.005;  // 秒
constexpr double kDecay = 0.25;    // 秒
constexpr double kSustain = 0.6;
constexpr double kRelease = 0.08;  // 秒。ブツッと切れないようにする
constexpr double kGain = 0.16;
constexpr double kBassGain = 0.5;  // 808ベースの大きさ
constexpr float kDrumGain = 0.55f;
constexpr double kChoke = 0.012;    // 秒。ハイハットを閉じた時
constexpr double kHandStop = 0.06;  // 秒。シンバルを手で押さえた時

}  // namespace

void TrackRenderer::start(double sampleRate) {
    sampleRate_ = sampleRate;
    voices_.fill(Voice{});
    voicing_ = false;
    eventCount_ = heldCount_ = 0;
    auditions_.fill(Audition{});
    pedalUntil_ = 0.0;
    pedalDown_ = false;
    if (instrument_) {
        instrument_->prepare(sampleRate, kBlock);
        instrument_->reset();
    }
}

void TrackRenderer::release() {
    if (!instrument_) return;
    eventCount_ = 0;  // まだ渡していない頼みは、渡さない
    for (std::size_t i = 0; i < heldCount_; ++i) push({0, held_[i].second, false});
    for (const Audition& a : auditions_) {
        if (a.left > 0) push({0, a.pitch, false});
    }
    if (pedalDown_) push({0, 0, false, 0.0f, true});
    if (eventCount_) {
        float left = 0.0f, right = 0.0f;  // 知らせを届けるための1サンプル。音は使わない
        instrument_->process(events_.data(), eventCount_, &left, &right, 1);
    }
    eventCount_ = heldCount_ = 0;
    auditions_.fill(Audition{});
    pedalDown_ = false;
}

void TrackRenderer::swapInstrument(std::shared_ptr<IInstrument>& instrument) {
    if (instrument != instrument_) release();  // 手放す音源に、鳴りっぱなしを残さない
    instrument_.swap(instrument);
}

void TrackRenderer::seek(double position) {
    next_ = std::lower_bound(notes_.begin(), notes_.end(), position,
                             [](const PlayNote& n, double p) { return n.start < p - 1e-9; }) -
            notes_.begin();
    // 途中から再生しても、踏んでいるはずのペダルは踏んだ状態にする
    pedalUntil_ = 0.0;
    for (std::size_t i = 0; i < next_; ++i) {
        if (notes_[i].pedal) pedalUntil_ = (std::max)(pedalUntil_, notes_[i].end);
    }
    for (Voice& v : voices_) {
        if (v.clip) v.active = false;
    }
    resume_ = true;
}

void TrackRenderer::resumeClips(double position) {
    resume_ = false;
    for (std::size_t i = 0; i < next_; ++i) {
        const PlayNote& note = notes_[i];
        if (!note.clip || !note.sample || note.end <= position + 1e-9) continue;
        Voice* voice = startVoice(note, 0);
        const std::size_t channels = note.sample->channels == 2 ? 2 : 1;
        const double done = (std::max)(0.0, (position - note.start) / (note.end - note.start));
        if (voice) voice->cursor = done * static_cast<double>(note.sample->data.size() / channels);
    }
}

void TrackRenderer::wrap(double length, double from) {
    for (Voice& v : voices_) v.end -= length;
    for (std::size_t i = 0; i < heldCount_; ++i) held_[i].first -= length;
    const double pedal = pedalUntil_ - length;
    seek(from);
    pedalUntil_ = (std::max)(pedalUntil_, pedal);
}

void TrackRenderer::audition(const PlayNote& note, double seconds) {
    if (instrument_ && !note.sample) {
        Audition* slot = &auditions_[0];
        for (Audition& a : auditions_) {
            if (a.left < slot->left) slot = &a;
        }
        if (slot->left > 0) push({0, slot->pitch, false});
        push({0, note.pitch, true, note.velocity});
        *slot = {static_cast<long>(seconds * sampleRate_) + 1, note.pitch};
        return;
    }
    if (Voice* voice = startVoice(note, 0)) voice->hold = seconds;
}

void TrackRenderer::releaseAuditions(int offset) {
    for (Audition& a : auditions_) {
        if (a.left > 0 && --a.left == 0) push({offset, a.pitch, false});
    }
}

bool TrackRenderer::sounding() const {
    return instrument_ || voicing_;
}

// ハイハットを閉じたら、開いて鳴っている音を止める
void TrackRenderer::choke(const PlayNote& note) {
    for (Voice& v : voices_) {
        if (v.active && v.sample && drums::chokes(note.pitch, v.pitch)) v.fade = 1.0 / (kChoke * sampleRate_);
    }
}

void TrackRenderer::press(const PlayNote& note, int offset) {
    if (heldCount_ >= held_.size()) return;
    held_[heldCount_++] = {note.end, note.pitch};
    push({offset, note.pitch, true, note.velocity});
}

void TrackRenderer::releaseDue(double position, int offset) {
    for (std::size_t i = 0; i < heldCount_;) {
        if (position + 1e-9 < held_[i].first) {
            ++i;
            continue;
        }
        push({offset, held_[i].second, false});
        held_[i] = held_[--heldCount_];
    }
    if (pedalDown_ && position + 1e-9 >= pedalUntil_) {
        push({offset, 0, false, 0.0f, true});
        pedalDown_ = false;
    }
}

TrackRenderer::Voice* TrackRenderer::startVoice(const PlayNote& note, int offset) {
    if (note.sample) {
        if (!note.clip) choke(note);
    } else if (instrument_) {
        press(note, offset);
        return nullptr;
    }
    if (note.bass808) {  // 808 は一度に1音。前の音は短く消す
        for (Voice& v : voices_) {
            if (v.active && v.is808) v.bass.cut();
        }
    }
    if (note.guitar) {  // 1本の弦で鳴るのは1音。前の音は短く消す
        for (Voice& v : voices_) {
            if (v.active && v.isGuitar && v.string == note.string) v.guitar.stop();
        }
    }
    // 空きが無ければ、一番古い音を止めて使う
    Voice* voice = &voices_[0];
    for (Voice& v : voices_) {
        if (!v.active) {
            voice = &v;
            break;
        }
        if (v.age > voice->age) voice = &v;
    }
    const double frequency = 440.0 * std::pow(2.0, (note.pitch - 69) / 12.0);
    *voice = {true, 0.0, frequency / sampleRate_, note.end};
    voicing_ = true;
    voice->pitch = note.pitch;
    voice->gain = note.velocity / kNormalVelocity;
    if (note.sample) {
        voice->sample = note.sample.get();
        voice->step = note.sample->rate / sampleRate_;
        voice->level = 1.0;
        voice->stop = note.stop;
        voice->clip = note.clip;
    }
    if (note.bass808) {
        voice->is808 = true;
        voice->bass.start(frequency, sampleRate_, note.knobs808);
    }
    if (note.guitar) {
        static constexpr int kOpen[6] = {40, 45, 50, 55, 59, 64};
        voice->isGuitar = true;
        voice->string = note.string;
        voice->guitar.start(note.string, note.pitch - kOpen[note.string], note.velocity, sampleRate_, note.style);
        voice->guitar.technique(note.technique, note.timing);
        voice->guitar.slide(note.slide);
    }
    return voice;
}

void TrackRenderer::voiceSample(double position, float& left, float& right) {
    bool any = false;
    for (Voice& v : voices_) {
        if (!v.active) continue;
        any = true;  // 鳴り終えた声は、次の1サンプルで外れる
        if (v.sample) {
            v.active = sampleSample(v, position, left, right);
            continue;
        }
        const bool held = v.hold > 0.0 ? v.age < v.hold : position + 1e-9 < v.end;
        float sample = 0.0f;
        if (v.is808) {
            sample = static_cast<float>(kBassGain) * v.bass.next(held) * v.gain;
            v.active = !v.bass.done();
        } else if (v.isGuitar) {
            sample = v.guitar.next(held);
            v.active = !v.guitar.done();
        } else {
            if (held) {
                v.level = v.age < kAttack ? v.age / kAttack
                                          : kSustain + (1.0 - kSustain) * std::exp(-(v.age - kAttack) / kDecay);
            } else {
                v.level -= 1.0 / (kRelease * sampleRate_);
                if (v.level <= 0.0) {
                    v.active = false;
                    continue;
                }
            }
            const double w = kTau * v.phase;
            sample = static_cast<float>(kGain * v.level * (std::sin(w) + 0.3 * std::sin(2 * w) + 0.12 * std::sin(3 * w))) *
                     v.gain;
            v.phase += v.step;
            v.phase -= std::floor(v.phase);
        }
        left += sample;
        right += sample;
        v.age += 1.0 / sampleRate_;
    }
    voicing_ = any;
}

bool TrackRenderer::sampleSample(Voice& v, double position, float& left, float& right) {
    const Sample& s = *v.sample;
    const std::size_t channels = s.channels == 2 ? 2 : 1;
    const std::size_t frames = s.data.size() / channels;
    const std::size_t at = static_cast<std::size_t>(v.cursor);
    if (at >= frames) return false;
    if (v.stop && v.fade == 0.0 && position + 1e-9 >= v.end) v.fade = 1.0 / (kHandStop * sampleRate_);
    v.level -= v.fade;
    if (v.level <= 0.0) return false;
    const float t = static_cast<float>(v.cursor - at);
    const auto read = [&](std::size_t channel) {
        const float a = s.data[at * channels + channel];
        const float b = at + 1 < frames ? s.data[(at + 1) * channels + channel] : 0.0f;
        return (a + (b - a) * t) * (v.clip ? 1.0f : kDrumGain * v.gain) * static_cast<float>(v.level);
    };
    left += read(0);
    right += read(channels - 1);
    v.cursor += v.step;
    v.age += 1.0 / sampleRate_;
    return true;
}

void TrackRenderer::playInstrument(int frames, float* left, float* right) noexcept {
    std::array<float, kBlock> wetLeft{}, wetRight{};
    instrument_->process(events_.data(), eventCount_, wetLeft.data(), wetRight.data(), frames);
    eventCount_ = 0;
    for (int i = 0; i < frames; ++i) {
        // 壊れた値を返す音源があっても、ほかの音は止めない
        if (std::isfinite(wetLeft[i])) left[i] += wetLeft[i];
        if (std::isfinite(wetRight[i])) right[i] += wetRight[i];
    }
}

void TrackRenderer::render(const double* positions, int frames, float* left, float* right) noexcept {
    for (int i = 0; i < frames; ++i) {
        const double position = positions[i];
        if (resume_) resumeClips(position);
        releaseDue(position, i);
        if (instrument_) releaseAuditions(i);
        for (; next_ < notes_.size() && notes_[next_].start <= position + 1e-9; ++next_) {
            const PlayNote& note = notes_[next_];
            if (note.pedal) pedalUntil_ = (std::max)(pedalUntil_, note.end);
            else startVoice(note, i);
        }
        if (instrument_ && !pedalDown_ && position + 1e-9 < pedalUntil_) {
            push({i, 0, true, 0.0f, true});
            pedalDown_ = true;
        }
        left[i] = right[i] = 0.0f;
        if (voicing_) voiceSample(position, left[i], right[i]);
    }
    if (instrument_) playInstrument(frames, left, right);
}

}  // namespace dropa
