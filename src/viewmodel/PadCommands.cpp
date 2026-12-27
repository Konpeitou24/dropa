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
    if (project_->setPadKnobs(r.at("id").get<int>(), r.at("pitch").get<int>(), knobs)) changed();
}

void MainViewModel::publishPadWave(const json& r) {
    const int id = r.value("id", 0);
    const int pitch = r.at("pitch").get<int>();
    for (const Track& track : project_->tracks()) {
        if (track.id != id || !track.drum || !drums::isPad(pitch)) continue;
        const SamplePtr sound = drums::padSound(track, pitch);
        view_.send(json{{"type", "padWave"}, {"id", id}, {"pitch", pitch},
                        {"peaks", sound ? drums::peaks(*sound, 200) : std::vector<float>{}}}.dump());
    }
}

}  // namespace dropa
