// 画面から届く命令の一覧。命令を増やす時は、ここに1行足す。
#include <unordered_map>

#include "../core/PathText.h"
#include "MainViewModel.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace dropa {

void MainViewModel::handle(const std::string& message) {
    using Handler = void (*)(MainViewModel&, const json&);

    // いつでも使える命令
    static const std::unordered_map<std::string, Handler> appCommands{
        {"ready", [](MainViewModel& self, const json&) { self.publishAll(); self.resendWaves(); self.publishUpdate(true); self.publishClipboardMidi(); }},
        {"browse", [](MainViewModel& self, const json& r) { self.browse(fromUtf8(r.at("path").get<std::string>())); }},
        {"newFolder", [](MainViewModel& self, const json& r) { self.createFolder(r.at("name").get<std::string>()); }},
        {"dropFolders", [](MainViewModel& self, const json& r) { if (!self.project_) self.dropFolders(r.value("paths", std::vector<std::string>{})); }},
        {"pasteProject", [](MainViewModel& self, const json& r) { if (!self.project_) self.pasteProject(fromUtf8(r.at("path").get<std::string>()), r.value("move", false)); }},
        {"moveProject", [](MainViewModel& self, const json& r) { if (!self.project_) self.moveProject(fromUtf8(r.at("path").get<std::string>()), fromUtf8(r.at("to").get<std::string>())); }},
        {"trashProject", [](MainViewModel& self, const json& r) { if (!self.project_) self.trashProject(fromUtf8(r.at("path").get<std::string>())); }},
        {"revealProject", [](MainViewModel& self, const json& r) { self.revealProject(fromUtf8(r.at("path").get<std::string>())); }},
        {"searchProjects", [](MainViewModel& self, const json&) { self.searchProjects(); }},
        {"create", [](MainViewModel& self, const json& r) { self.createProject(r); }},
        {"open", [](MainViewModel& self, const json& r) { self.openProject(fromUtf8(r.at("path").get<std::string>())); }},
        {"inspect", [](MainViewModel& self, const json& r) { self.publishInfo(fromUtf8(r.at("path").get<std::string>())); }},
        {"home", [](MainViewModel& self, const json&) { self.goHome(); }},
        {"logError", [](MainViewModel& self, const json& r) { self.log_.write("ui", r.at("detail").get<std::string>()); }},
        {"setMetronome", [](MainViewModel& self, const json& r) { self.setMetronome(r.at("on").get<bool>()); }},
        {"cacheSettings", [](MainViewModel& self, const json& r) { self.setCache(r); }},
        {"cacheUsage", [](MainViewModel& self, const json&) { self.publishCacheUsage(); }},
        {"cacheClear", [](MainViewModel& self, const json&) { self.audio_.clearCache(); self.publishCacheUsage(); }},
        {"audioSettings", [](MainViewModel& self, const json& r) { self.setAudio(r); }},
        {"audioDevices", [](MainViewModel& self, const json& r) { self.listAudio(r); }},
        {"audioPanel", [](MainViewModel& self, const json&) { self.audio_.openAudioPanel(); }},
        {"audioTest", [](MainViewModel& self, const json&) { self.testSound(); }},
        {"updateCheck", [](MainViewModel& self, const json& r) { self.checkUpdate(r.value("channel", "")); }},
        {"updateDownload", [](MainViewModel& self, const json&) { self.downloadUpdate(); }},
        {"updateApply", [](MainViewModel& self, const json&) { self.applyUpdate(); }},
        {"scanPlugins", [](MainViewModel& self, const json& r) { self.publishPlugins(r); }},
    };

    // 曲を開いている時だけ使える命令
    static const std::unordered_map<std::string, Handler> projectCommands{
        {"save", [](MainViewModel& self, const json&) { self.saveByUser(); }},
        {"undo", [](MainViewModel& self, const json&) { self.finishRecording(); self.restore(self.history_.undo()); }},  // 録音中なら、先に録れた分を置く
        {"redo", [](MainViewModel& self, const json&) { self.finishRecording(); self.restore(self.history_.redo()); }},
        {"seek", [](MainViewModel& self, const json& r) { self.seek(r.at("beat").get<double>()); }},
        {"setLoop", [](MainViewModel& self, const json& r) { self.setLoop(r.at("from").get<double>(), r.at("to").get<double>()); }},
        {"togglePlay", [](MainViewModel& self, const json&) { self.togglePlay(); }},
        {"panic", [](MainViewModel& self, const json&) { self.panic(); }},
        {"addTrack", [](MainViewModel& self, const json&) { self.addTrack(); }},
        {"addAudioTrack", [](MainViewModel& self, const json&) { self.addAudioTrack(); }},
        {"toggleRecord", [](MainViewModel& self, const json& r) { self.toggleRecord(r); }},
        {"moveTrack", [](MainViewModel& self, const json& r) { self.moveTrack(r.at("id").get<int>(), r.at("to").get<int>()); }},
        {"moveTracks", [](MainViewModel& self, const json& r) { self.moveTracks(r.at("ids").get<std::vector<int>>(), r.at("to").get<int>()); }},
        {"removeTracks", [](MainViewModel& self, const json& r) { self.removeTracks(r.at("ids").get<std::vector<int>>()); }},
        {"removeTrack", [](MainViewModel& self, const json& r) { self.removeTrack(r.at("id").get<int>()); }},
        {"setNotes", [](MainViewModel& self, const json& r) { self.setNotes(r); }},
        {"copyMidi", [](MainViewModel& self, const json& r) { self.copyMidi(r); }},
        {"setRanges", [](MainViewModel& self, const json& r) { self.setRanges(r); }},
        {"setPlugin", [](MainViewModel& self, const json& r) { self.setPlugin(r); }},
        {"openPlugin", [](MainViewModel& self, const json& r) { self.openPlugin(r); }},
        {"setAudioTrack", [](MainViewModel& self, const json& r) { self.setAudioTrack(r); }},
        {"midiNote", [](MainViewModel& self, const json& r) { self.midiNote(r); }},
        {"editClips", [](MainViewModel& self, const json& r) { self.editClips(r); }},
        {"pitch", [](MainViewModel& self, const json& r) { self.publishPitch(r); }},
        {"setTune", [](MainViewModel& self, const json& r) { self.setTune(r); }},
        {"setDrum", [](MainViewModel& self, const json& r) { self.setDrum(r); }},
        {"setGuitar", [](MainViewModel& self, const json& r) { self.setGuitar(r); }},
        {"setGuitarKnob", [](MainViewModel& self, const json& r) { self.setGuitarKnob(r); }},
        {"set808", [](MainViewModel& self, const json& r) { self.setKnob808(r); }},
        {"setBass808", [](MainViewModel& self, const json& r) { self.setBass808(r); }},
        {"setRows", [](MainViewModel& self, const json& r) { self.setRows(r); }},
        {"renamePad", [](MainViewModel& self, const json& r) { self.renamePad(r); }},
        {"removePad", [](MainViewModel& self, const json& r) { self.removePad(r); }},
        {"importAudio", [](MainViewModel& self, const json& r) { self.importAudio(r); }},
        {"setSample", [](MainViewModel& self, const json& r) { self.setSample(r); }},
        {"setPadMix", [](MainViewModel& self, const json& r) { self.setPadMix(r); }},
        {"setPadKnobs", [](MainViewModel& self, const json& r) { self.setPadKnobs(r); }},
        {"setResonator", [](MainViewModel& self, const json& r) { self.setResonator(r); }},
        {"setSwing", [](MainViewModel& self, const json& r) { self.setSwing(r); }},
        {"padWave", [](MainViewModel& self, const json& r) { self.publishPadWave(r); }},
        {"splitDrums", [](MainViewModel& self, const json& r) { self.splitDrums(r); }},
        {"audition", [](MainViewModel& self, const json& r) { self.audition(r); }},
        {"renameTrack", [](MainViewModel& self, const json& r) { self.renameTrack(r.at("id").get<int>(), r.at("name").get<std::string>()); }},
        {"setChannel", [](MainViewModel& self, const json& r) { self.setChannel(r); }},
        {"setMaster", [](MainViewModel& self, const json& r) { self.setMaster(r); }},
        {"placeStrips", [](MainViewModel& self, const json& r) { self.placeStrips(r); }},
        {"syncTempo", [](MainViewModel& self, const json& r) { self.syncTempo(r.at("id").get<int>()); }},
        {"detectKey", [](MainViewModel& self, const json& r) { self.detectKey(r.at("id").get<int>()); }},
        {"setBpm", [](MainViewModel& self, const json& r) { self.setBpm(r.at("bpm").get<double>(), r.value("commit", true)); }},
        {"addEffect", [](MainViewModel& self, const json& r) { self.addEffect(r); }},
        {"openEffect", [](MainViewModel& self, const json& r) { self.openEffect(r); }},
        {"removeEffect", [](MainViewModel& self, const json& r) { self.removeEffect(r); }},
        {"moveEffect", [](MainViewModel& self, const json& r) { self.moveEffect(r); }},
        {"setEffect", [](MainViewModel& self, const json& r) { self.setEffect(r); }},
        {"addSend", [](MainViewModel& self, const json& r) { self.addSend(r); }},
        {"removeSend", [](MainViewModel& self, const json& r) { self.removeSend(r); }},
        {"setSend", [](MainViewModel& self, const json& r) { self.setSend(r); }},
        {"setAutomationTrack", [](MainViewModel& self, const json& r) { self.setAutomationTrack(r); }},
        {"setAutomation", [](MainViewModel& self, const json& r) { self.setAutomation(r); }},
        {"setOutput", [](MainViewModel& self, const json& r) { self.setOutput(r); }},
        {"setTranspose", [](MainViewModel& self, const json& r) { self.setTranspose(r); }},
        {"export", [](MainViewModel& self, const json& r) { self.startExport(r); }},
        {"exportCancel", [](MainViewModel& self, const json&) { self.cancelExport(); }},
        {"exportInfo", [](MainViewModel& self, const json&) { self.publishExport(); }},
        {"setPeek", [](MainViewModel& self, const json& r) { self.setPeek(r); }},
    };

    const json request = json::parse(message, nullptr, false);
    if (!request.is_object()) return;
    // 書き出し中は、曲を変える命令も鳴らす命令も受けない
    if (export_) {
        const auto name = request.find("type");
        if (name == request.end() || (*name != "exportCancel" && *name != "ready" && *name != "logError")) return;
    }
    std::string type;
    try {
        type = request.value("type", "");
        if (const auto found = appCommands.find(type); found != appCommands.end()) {
            found->second(*this, request);
        } else if (const auto inProject = projectCommands.find(type); project_ && inProject != projectCommands.end()) {
            inProject->second(*this, request);
        }
    } catch (const json::exception& error) {
        log_.write("command " + type, error.what());  // 形式の違う命令は、記録だけして無視する
    } catch (const std::exception& error) {
        log_.write("command " + type, error.what());
        recover();
    } catch (...) {
        log_.write("command " + type, "unknown exception");
        recover();  // 外部の部品は、標準以外の例外を投げることがある
    }
}

}  // namespace dropa
