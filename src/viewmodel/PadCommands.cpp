#include "MainViewModel.h"

#include "../core/Drums.h"
#include "../core/PadShape.h"

#include <nlohmann/json.hpp>

// ドラムの画面からの操作: パッドのつまみと、液晶に出す波形
namespace dropa {
using nlohmann::json;

void MainViewModel::setPadKnobs(const json& r) {
    PadKnobs knobs{};
    const json& values = r.at("values");
    if (values.size() != knobs.size()) return;
    for (std::size_t i = 0; i < knobs.size(); ++i) knobs[i] = values.at(i).get<double>();
    tuned(project_->setPadKnobs(r.at("id").get<int>(), r.at("pitch").get<int>(), knobs), r.value("commit", true));
}

void MainViewModel::setPadMix(const json& r) {
    const PadMix mix{r.at("volume").get<double>(), r.at("pan").get<double>()};
    tuned(project_->setPadMix(r.at("id").get<int>(), r.at("pitch").get<int>(), mix), r.value("commit", true));
}

void MainViewModel::setResonator(const json& r) {
    Resonator values{};
    const json& list = r.at("values");
    if (list.size() != values.size()) return;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = list.at(i).get<double>();
    tuned(project_->setResonator(r.at("id").get<int>(), values), r.value("commit", true));
}

void MainViewModel::setSwing(const json& r) {
    tuned(project_->setSwing(r.at("id").get<int>(), r.at("value").get<double>()), r.value("commit", true));
}

void MainViewModel::publishPadWave(const json& r) {
    const int id = r.value("id", 0);
    const int pitch = r.at("pitch").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id || !track.drum || !drums::isPad(pitch)) continue;
        // 回している途中の値(values / resonator)が付いていたら、曲は変えずに波形だけ作る
        SamplePtr sound;
        if (r.contains("values")) {
            PadKnobs knobs = kFlatKnobs;
            Resonator resonator = track.resonator;
            for (std::size_t i = 0; i < knobs.size() && i < r["values"].size(); ++i) knobs[i] = r["values"][i].get<double>();
            for (std::size_t i = 0; r.contains("resonator") && i < resonator.size(); ++i) resonator[i] = r["resonator"].at(i).get<double>();
            const auto loaded = track.pads.find(pitch);
            const SamplePtr source = loaded != track.pads.end() ? loaded->second : drums::builtin(pitch);
            if (source) sound = drums::shaped(*source, knobs, resonator);
        } else {
            sound = drums::padSound(track, pitch);
        }
        view_.send(json{{"type", "padWave"}, {"id", id}, {"pitch", pitch},
                        {"peaks", sound ? drums::peaks(*sound, 200) : std::vector<float>{}}}.dump());
    }
}

}  // namespace dropa
