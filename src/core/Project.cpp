#include "Project.h"
#include "Drums.h"

#include <algorithm>
#include <string>
#include <cstdint>
#include <cmath>
#include <set>
#include <utility>

namespace dropa {
namespace {

constexpr double kMaxBeats = 100000.0;

}  // namespace

Track* Project::findTrack(int id) {
    for (Track& track : tracks_) {
        if (track.id == id) return &track;
    }
    return nullptr;
}

void Project::assignNumbers() {
    const auto kind = [](const Track& t) { return t.guitar ? 5 : t.audio ? 4 : t.drum ? 2 : t.bass808 ? 1 : t.plugin ? 3 : 0; };
    std::set<std::pair<int, int>> used;  // (種類, 番号)
    for (Track& t : tracks_) {
        if (!t.name.empty() || (t.number > 0 && !used.insert({kind(t), t.number}).second)) t.number = 0;
    }
    for (Track& t : tracks_) {
        if (!t.name.empty() || t.number > 0) continue;
        int number = 1;
        while (!used.insert({kind(t), number}).second) ++number;
        t.number = number;
    }
}

bool Project::renameTrack(int id, std::string name) {
    Track* track = findTrack(id);
    if (!track || track->name == name) return false;
    track->name = std::move(name);
    assignNumbers();
    return true;
}

bool Project::setNotes(int trackId, double from, double to, const std::vector<Note>& notes) {
    Track* track = findTrack(trackId);
    if (!track || track->audio || !(from >= 0.0 && to > from && to <= kMaxBeats)) return false;
    const auto inRange = [&](double start) { return start >= from && start < to; };
    auto& all = track->notes;
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Note& n) { return inRange(n.start); }), all.end());
    for (const Note& n : notes) {
        if (n.pitch >= 0 && n.pitch <= 127 && inRange(n.start) && n.length > 0.0 && n.length <= kMaxBeats) {
            all.push_back(n);
            all.back().chord = std::clamp(n.chord, 0, 2);
            all.back().velocity = std::clamp(n.velocity, 1, 127);
            all.back().technique = std::clamp(n.technique, 0, 7);
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    return true;
}

bool Project::addNotes(int trackId, const std::vector<Note>& notes) {
    Track* track = findTrack(trackId);
    if (!track || track->audio || notes.empty()) return false;
    auto& all = track->notes;
    for (const Note& n : notes) {
        all.erase(std::remove_if(all.begin(), all.end(), [&](const Note& old) {
            return old.pitch == n.pitch && std::abs(old.start - n.start) < 0.01;
        }), all.end());
        all.push_back(n);
    }
    std::stable_sort(all.begin(), all.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    return true;
}

bool Project::tuneClip(int id, int index, std::vector<Tune> tunes) {
    Track* track = findTrack(id);
    if (!track || index < 0 || index >= static_cast<int>(track->clips.size())) return false;
    applyTunes(track->clips[index], std::move(tunes));
    return true;
}

void applyTunes(Clip& clip, std::vector<Tune> tunes) {
    const SamplePtr source = clip.source ? clip.source : clip.sample;
    tunes.erase(std::remove_if(tunes.begin(), tunes.end(), [](const Tune& t) {
        return t.shift == 0.0f && t.correct == 0.0f && t.flat == 0.0f && t.smooth == 0.0f;
    }), tunes.end());
    clip.source = nullptr;
    clip.tunes.clear();
    clip.sample = source;
    if (tunes.empty()) return;
    std::uint32_t hash = 2166136261u;  // 直し方が違えば別の音(先読みや波形を作り直させる)
    for (const Tune& t : tunes) {
        const std::string text = std::to_string(t.note) + "," + std::to_string(t.shift) + "," + std::to_string(t.correct) + "," +
                                 std::to_string(t.flat) + "," + std::to_string(t.key) + "," + std::to_string(t.smooth);
        for (char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    Sample tuned{source->id.substr(0, 48) + "-t" + std::to_string(hash), source->name, source->rate, source->channels,
                 retune(*source, analyzePitch(*source), tunes)};
    clip.source = source;
    clip.tunes = std::move(tunes);
    clip.sample = std::make_shared<const Sample>(std::move(tuned));
}

bool Project::setChannel(int id, double volume, double pan, bool mute, bool solo) {
    Track* track = findTrack(id);
    if (!track) return false;
    ChannelStrip& strip = track->strip;
    strip.volume = std::clamp(volume, 0.0, kMaxGain);
    strip.pan = std::clamp(pan, -1.0, 1.0);
    strip.mute = mute;
    strip.solo = solo;
    return true;
}

bool Project::placeStrip(int id, int column, int row) {
    Track* track = findTrack(id);
    if (!track || column < 0 || column > 999 || row < 0 || row > 9) return false;
    track->strip.column = column;
    track->strip.row = row;
    return true;
}

bool Project::setDrum(int id, bool drum) {
    Track* track = findTrack(id);
    if (!track || (!track->audio && track->drum == drum)) return false;
    track->audio = false;
    track->drum = drum;
    track->guitar = false;
    track->plugin.reset();
    track->number = 0;  // 種類が変わったので、番号を振り直す
    assignNumbers();
    return true;
}

bool Project::setPlugin(int id, PluginRef plugin) {
    Track* track = findTrack(id);
    if (!track || plugin.path.empty() || plugin.classId.empty()) return false;
    if (track->plugin && track->plugin->path == plugin.path && track->plugin->classId == plugin.classId) return false;
    track->audio = track->drum = track->bass808 = track->guitar = false;
    track->plugin = std::move(plugin);
    track->number = 0;
    assignNumbers();
    return true;
}

bool Project::setPluginState(int id, const std::string& component, const std::string& controller) {
    Track* track = findTrack(id);
    if (!track || !track->plugin) return false;
    PluginRef& plugin = *track->plugin;
    const auto same = [](const std::shared_ptr<const std::string>& a, const std::string& b) {
        return a ? *a == b : b.empty();
    };
    if (same(plugin.component, component) && same(plugin.controller, controller)) return false;
    plugin.component = std::make_shared<const std::string>(component);
    plugin.controller = std::make_shared<const std::string>(controller);
    return true;
}

bool Project::setBass808(int id, bool bass808) {
    Track* track = findTrack(id);
    if (!track || (!track->audio && !track->drum && !track->plugin && !track->guitar && track->bass808 == bass808)) return false;
    track->plugin.reset();
    track->audio = track->drum = track->guitar = false;
    track->bass808 = bass808;
    track->number = 0;
    assignNumbers();
    return true;
}

bool Project::setKnob808(int id, int knob, double value) {
    Track* track = findTrack(id);
    if (!track || knob < 0 || knob >= static_cast<int>(track->knobs808.size())) return false;
    value = std::clamp(value, 0.0, 1.0);
    if (track->knobs808[knob] == value) return false;
    track->knobs808[knob] = value;
    return true;
}

bool Project::setGuitar(int id) {
    Track* track = findTrack(id);
    if (!track || track->guitar) return false;
    track->plugin.reset();
    track->audio = track->drum = track->bass808 = false;
    track->guitar = true;
    track->number = 0;
    assignNumbers();
    return true;
}

bool Project::setGuitarKnob(int id, int knob, double value) {
    Track* track = findTrack(id);
    if (!track || knob < 0 || knob >= static_cast<int>(track->knobsGuitar.size())) return false;
    value = std::clamp(value, 0.0, 1.0);
    if (track->knobsGuitar[knob] == value) return false;
    track->knobsGuitar[knob] = value;
    return true;
}

bool Project::setSample(int id, int pitch, SamplePtr sample) {
    Track* track = findTrack(id);
    if (!track || !track->drum || pitch < 0 || pitch > 127) return false;
    if (sample) track->pads[pitch] = std::move(sample);
    else if (track->pads.erase(pitch) == 0) return false;
    return true;
}

bool Project::setPadKnobs(int id, int pitch, PadKnobs knobs) {
    Track* track = findTrack(id);
    if (!track || !track->drum || !drums::isPad(pitch)) return false;
    for (double& value : knobs) value = std::clamp(value, 0.0, 1.0);
    const auto found = track->padKnobs.find(pitch);
    if (knobs == (found == track->padKnobs.end() ? kFlatKnobs : found->second)) return false;
    if (knobs == kFlatKnobs) track->padKnobs.erase(pitch);
    else track->padKnobs[pitch] = knobs;
    return true;
}

bool Project::setPadMix(int id, int pitch, PadMix mix) {
    Track* track = findTrack(id);
    if (!track || !track->drum || !drums::isPad(pitch)) return false;
    mix = {std::clamp(mix.volume, 0.0, 2.0), std::clamp(mix.pan, -1.0, 1.0)};
    const auto found = track->padMix.find(pitch);
    if (mix == (found == track->padMix.end() ? PadMix{} : found->second)) return false;
    if (mix == PadMix{}) track->padMix.erase(pitch);
    else track->padMix[pitch] = mix;
    return true;
}

bool Project::setSwing(int id, double value) {
    Track* track = findTrack(id);
    value = std::clamp(value, 0.0, 1.0);
    if (!track || !track->drum || track->swing == value) return false;
    track->swing = value;
    return true;
}

bool Project::setResonator(int id, Resonator values) {
    Track* track = findTrack(id);
    if (!track || !track->drum) return false;
    for (double& value : values) value = std::clamp(value, 0.0, 1.0);
    if (track->resonator == values) return false;
    track->resonator = values;
    return true;
}

bool Project::setRows(int id, std::vector<int> rows) {
    Track* track = findTrack(id);
    if (!track || !track->drum) return false;
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](int pitch) { return !drums::isPad(pitch); }), rows.end());
    if (track->rows == rows) return false;
    track->rows = std::move(rows);
    return true;
}

bool Project::renamePad(int id, int pitch, std::string name) {
    Track* track = findTrack(id);
    if (!track || !track->drum || !drums::isPad(pitch)) return false;
    if (name.empty()) return track->padNames.erase(pitch) > 0;
    if (track->padNames[pitch] == name) return false;
    track->padNames[pitch] = std::move(name);
    return true;
}

bool Project::removePad(int id, int pitch, std::vector<int> rows) {
    Track* track = findTrack(id);
    if (!track || !track->drum) return false;
    const auto kept = std::remove_if(track->notes.begin(), track->notes.end(), [pitch](const Note& note) { return note.pitch == pitch; });
    const bool silenced = kept != track->notes.end();
    track->notes.erase(kept, track->notes.end());
    const bool cleared = track->pads.erase(pitch) + track->padNames.erase(pitch) + track->padKnobs.erase(pitch) + track->padMix.erase(pitch) > 0 || silenced;
    return setRows(id, std::move(rows)) || cleared;
}

bool Project::splitDrums(int id, const std::vector<std::pair<std::string, std::vector<int>>>& groups) {
    Track* found = findTrack(id);
    if (!found || !found->drum) return false;
    Track source = *found;
    std::vector<Track> parts;
    for (const auto& [name, pitches] : groups) {
        Track part{0, name};
        part.drum = true;
        part.strip = source.strip;
        part.strip.column = part.strip.row = -1;
        const auto in = [&pitches = pitches](int pitch) { return std::find(pitches.begin(), pitches.end(), pitch) != pitches.end(); };
        const auto moved = std::stable_partition(source.notes.begin(), source.notes.end(), [&](const Note& n) { return !in(n.pitch); });
        if (moved == source.notes.end()) continue;  // 使っていないまとまりは作らない
        part.notes.assign(moved, source.notes.end());
        source.notes.erase(moved, source.notes.end());
        for (const auto& [pitch, sample] : source.pads) {
            if (in(pitch)) part.pads[pitch] = sample;
        }
        part.resonator = source.resonator;
        part.swing = source.swing;
        for (const auto& [pitch, knobs] : source.padKnobs) {
            if (in(pitch)) part.padKnobs[pitch] = knobs;
        }
        for (const auto& [pitch, mix] : source.padMix) {
            if (in(pitch)) part.padMix[pitch] = mix;
        }
        for (const auto& [pitch, label] : source.padNames) {
            if (in(pitch)) part.padNames[pitch] = label;
        }
        part.id = nextId_++;
        parts.push_back(std::move(part));
    }
    if (parts.empty()) return false;
    auto at = tracks_.begin() + (found - tracks_.data());
    if (source.notes.empty()) at = tracks_.erase(at);
    else *at++ = std::move(source);  // どのまとまりにも無い音は、元のトラックに残す
    tracks_.insert(at, parts.begin(), parts.end());
    return true;
}

std::vector<Effect>* Project::chain(int target) {
    if (target == 0) return &inserts;
    Track* track = findTrack(target);
    return track ? &track->inserts : nullptr;
}

int Project::addEffect(int target, const std::string& type) {
    std::vector<Effect>* list = chain(target);
    Effect effect{nextEffect_, type, true, {}};
    if (!list || list->size() >= kMaxInserts || !effectDefaults(type, effect.values)) return 0;
    list->push_back(std::move(effect));
    return nextEffect_++;
}

bool Project::removeEffect(int target, int effect) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    const auto end = std::remove_if(list->begin(), list->end(), [effect](const Effect& e) { return e.id == effect; });
    if (end == list->end()) return false;
    list->erase(end, list->end());
    return true;
}

bool Project::moveEffect(int target, int effect, int to) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    const auto found = std::find_if(list->begin(), list->end(), [effect](const Effect& e) { return e.id == effect; });
    if (found == list->end()) return false;
    const int from = static_cast<int>(found - list->begin());
    to = std::clamp(to, 0, static_cast<int>(list->size()) - 1);
    if (to == from) return false;
    Effect moved = std::move(*found);
    list->erase(found);
    list->insert(list->begin() + to, std::move(moved));
    return true;
}

bool Project::setEffect(int target, int effect, bool on, std::array<double, 4> values) {
    std::vector<Effect>* list = chain(target);
    if (!list) return false;
    for (double& v : values) v = v >= 0.0 ? (std::min)(v, 1.0) : 0.0;
    for (Effect& e : *list) {
        if (e.id != effect) continue;
        if (e.on == on && e.values == values) return false;
        e.on = on;
        e.values = values;
        return true;
    }
    return false;
}

void Project::restoreInserts(int target, std::vector<Effect> effects) {
    std::vector<Effect>* list = chain(target);
    if (!list) return;
    if (effects.size() > kMaxInserts) effects.resize(kMaxInserts);
    for (const Effect& e : effects) nextEffect_ = (std::max)(nextEffect_, e.id + 1);
    *list = std::move(effects);
}

void Project::setMaster(double volume) {
    master = std::clamp(volume, 0.0, kMaxGain);
}

bool Project::setTransposes(std::vector<Transpose> list) {
    list.erase(std::remove_if(list.begin(), list.end(),
                              [](const Transpose& t) { return !(t.beat >= 0.0 && t.beat <= kMaxBeats); }),
               list.end());
    for (Transpose& t : list) {
        t.beat = std::floor(t.beat / 4.0) * 4.0;
        t.semitones = std::clamp(t.semitones, -kMaxTranspose, kMaxTranspose);
    }
    std::stable_sort(list.begin(), list.end(), [](const Transpose& a, const Transpose& b) { return a.beat < b.beat; });
    std::vector<Transpose> result;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (i + 1 < list.size() && list[i + 1].beat == list[i].beat) continue;  // 同じ小節は後の指定
        if (list[i].semitones != (result.empty() ? 0 : result.back().semitones)) result.push_back(list[i]);
    }
    const bool same = std::equal(result.begin(), result.end(), transposes_.begin(), transposes_.end(),
                                 [](const Transpose& a, const Transpose& b) { return a.beat == b.beat && a.semitones == b.semitones; });
    transposes_ = std::move(result);
    return !same;
}

int Project::transposeAt(double beat) const {
    int semitones = 0;
    for (const Transpose& t : transposes_) {
        if (t.beat > beat + 1e-9) break;
        semitones = t.semitones;
    }
    return semitones;
}

void Project::setBpm(double value) {
    bpm = std::clamp(value, kMinBpm, kMaxBpm);
}

const Track& Project::addInstrumentTrack() {
    const int id = nextId_++;
    tracks_.push_back({id, ""});
    assignNumbers();
    return tracks_.back();
}

const Track& Project::addAudioTrack() {
    Track track{nextId_++, ""};
    track.audio = true;
    tracks_.push_back(std::move(track));
    assignNumbers();
    return tracks_.back();
}

namespace {

constexpr double kSliver = 0.001;  // 拍。これより短い切れ端は捨てる

// clip の from〜to 拍の部分だけを写す。直し方は、同じ所の塊へ引き継ぐ
Clip part(const Clip& clip, double from, double to, double bpm) {
    const Sample& source = clip.source ? *clip.source : *clip.sample;
    const std::size_t channels = source.channels == 2 ? 2 : 1;
    const std::size_t frames = source.data.size() / channels;
    const auto frame = [&](double beat) {
        return std::min(frames, static_cast<std::size_t>(std::llround((beat - clip.start) * 60.0 / bpm * source.rate)));
    };
    std::uint32_t hash = 2166136261u;  // 切り出した所が違えば別の名前
    for (char c : source.id + ":" + std::to_string(frame(from)) + ":" + std::to_string(frame(to))) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    Sample cut{source.id.substr(0, 24) + "-p" + std::to_string(hash), source.name, source.rate, source.channels, {}};
    cut.data.assign(source.data.begin() + frame(from) * channels, source.data.begin() + frame(to) * channels);
    Clip out{from, std::make_shared<const Sample>(std::move(cut)), nullptr, {}};
    if (clip.tunes.empty()) return out;
    const PitchTrack whole = analyzePitch(source), piece = analyzePitch(*out.sample);
    const int offset = static_cast<int>(std::llround(frame(from) / (source.rate * PitchTrack::kHop)));
    std::vector<Tune> tunes;
    for (std::size_t i = 0; i < piece.notes.size(); ++i) {
        int most = 0;
        Tune found{};
        for (const Tune& t : clip.tunes) {
            if (t.note < 0 || t.note >= static_cast<int>(whole.notes.size())) continue;
            const int overlap = std::min(piece.notes[i].to + offset, whole.notes[t.note].to) -
                                std::max(piece.notes[i].from + offset, whole.notes[t.note].from);
            if (overlap > most) most = overlap, found = t;
        }
        found.note = static_cast<int>(i);
        if (most > 0) tunes.push_back(found);
    }
    applyTunes(out, std::move(tunes));
    return out;
}

// from〜to 拍を空ける。掛かった録音は、残る部分に分ける
std::vector<Clip> cleared(const std::vector<Clip>& clips, double from, double to, double bpm) {
    std::vector<Clip> next;
    for (const Clip& old : clips) {
        const double end = old.start + clipBeats(old, bpm);
        if (end <= from || old.start >= to) {
            next.push_back(old);
            continue;
        }
        if (from - old.start > kSliver) next.push_back(part(old, old.start, from, bpm));
        if (end - to > kSliver) next.push_back(part(old, to, end, bpm));
    }
    return next;
}

}  // namespace

bool Project::setAudioTrack(int id) {
    Track* track = findTrack(id);
    if (!track || track->audio) return false;
    track->audio = true;
    track->drum = track->bass808 = track->guitar = false;
    track->plugin.reset();
    track->number = 0;
    assignNumbers();
    return true;
}

bool Project::addClip(int id, Clip clip) {
    Track* track = findTrack(id);
    if (!track || !track->audio || !clip.sample || clip.sample->data.empty() || !(clip.start >= 0.0)) return false;
    std::vector<Clip> next = cleared(track->clips, clip.start, clip.start + clipBeats(clip, bpm), bpm);
    next.push_back(std::move(clip));
    std::sort(next.begin(), next.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
    track->clips = std::move(next);
    return true;
}

bool Project::eraseRange(int id, double from, double to) {
    Track* track = findTrack(id);
    if (!track || !track->audio || !(to > from)) return false;
    const bool touched = std::any_of(track->clips.begin(), track->clips.end(), [&](const Clip& c) {
        return c.start < to && c.start + clipBeats(c, bpm) > from;
    });
    if (touched) track->clips = cleared(track->clips, from, to, bpm);
    return touched;
}

std::vector<Clip> Project::copyRange(int id, double from, double to) const {
    std::vector<Clip> out;
    for (const Track& track : tracks_) {
        if (track.id != id || !track.audio) continue;
        for (const Clip& clip : track.clips) {
            const double begin = std::max(from, clip.start), end = std::min(to, clip.start + clipBeats(clip, bpm));
            if (end - begin <= kSliver) continue;
            const bool whole = begin == clip.start && end == clip.start + clipBeats(clip, bpm);
            out.push_back(whole ? clip : part(clip, begin, end, bpm));
            out.back().start = begin - from;
        }
    }
    return out;
}

bool Project::pasteClips(int id, double at, double span, const std::vector<Clip>& clips) {
    Track* track = findTrack(id);
    if (!track || !track->audio || !(at >= 0.0) || clips.empty()) return false;
    std::vector<Clip> next = cleared(track->clips, at, at + span, bpm);
    for (Clip clip : clips) {
        clip.start += at;
        next.push_back(std::move(clip));
    }
    std::sort(next.begin(), next.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
    track->clips = std::move(next);
    return true;
}

void Project::restoreTrack(Track track) {
    nextId_ = std::max(nextId_, track.id + 1);
    tracks_.push_back(std::move(track));
    assignNumbers();
}

bool Project::moveTrack(int id, int to) {
    Track* track = findTrack(id);
    if (!track) return false;
    const int from = static_cast<int>(track - tracks_.data());
    to = std::clamp(to, 0, static_cast<int>(tracks_.size()) - 1);
    if (from == to) return false;
    const auto begin = tracks_.begin();
    if (from < to) std::rotate(begin + from, begin + from + 1, begin + to + 1);
    else std::rotate(begin + to, begin + from, begin + from + 1);
    return true;
}

bool Project::removeTrack(int id) {
    const auto it = std::find_if(tracks_.begin(), tracks_.end(),
                                 [id](const Track& t) { return t.id == id; });
    if (it == tracks_.end()) return false;
    tracks_.erase(it);
    return true;
}

}  // namespace dropa
