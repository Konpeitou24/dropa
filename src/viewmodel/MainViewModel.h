#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../audio/IAudioEngine.h"
#include "../core/ChordFinder.h"
#include "../core/Exporter.h"
#include "../core/FileOps.h"
#include "../core/FolderBrowser.h"
#include "../core/History.h"
#include "../core/IErrorLog.h"
#include "../core/IProjectStore.h"
#include "../core/IUpdater.h"
#include "IAutoSaver.h"
#include "IPluginHost.h"
#include "IViewChannel.h"

namespace dropa {

// 画面からの命令(JSON)を受けて Model を変更し、結果を画面へ返す。
class MainViewModel {
public:
    MainViewModel(IProjectStore& store, IViewChannel& view, IAutoSaver& autoSaver, IAudioEngine& audio,
                  std::vector<Place> places, std::filesystem::path startFolder,
                  IErrorLog& log = NoErrorLog::instance())
        : store_(store), view_(view), autoSaver_(autoSaver), audio_(audio),
          places_(std::move(places)), folder_(std::move(startFolder)), log_(log) {}

    void setStandardPluginFolders(std::vector<std::filesystem::path> folders) { pluginFolders_ = std::move(folders); }
    void setPluginHost(IPluginHost& host);
    void pluginEdited();  // 音源の画面で何か変えた: 保存を予約する
    void setUpdater(IUpdater& updater) { updater_ = &updater; }
    void setTrash(IFileTrash& trash) { trash_ = &trash; }
    void setReveal(IFileReveal& reveal) { reveal_ = &reveal; }
    void setExport(std::filesystem::path folder, WriterFactory writers) {  // 書き出し先の既定と、ファイルの作り方
        exportFolder_ = std::move(folder);
        writers_ = std::move(writers);
    }
    void publishPickedFolder(const std::filesystem::path& folder);  // フォルダ選択の窓で選ばれた
    // クリップボードのファイル(main で繋ぐ)
    std::function<bool(const std::filesystem::path&)> clipboardPut;
    std::function<std::filesystem::path()> clipboardMidi;
    void publishClipboardMidi();  // コピーされた MIDI ファイルがあれば、画面へ渡す

    void handle(const std::string& message);
    bool save();          // 未保存の変更があれば保存する
    bool closeProject();  // 保存してから閉じる。保存できなければ閉じない
    void discardProject();

    bool busy() const {
        return playing_ || export_ || audio_.wavesPending() || updating() || (plugins_ && plugins_->scanning());
    }  // tick を呼び続ける必要がある

    bool isPlaying() const { return playing_; }
    void tick();  // 再生中に定期的に呼んで、位置を画面へ送る
    void finishRecording();  // 録音中なら、ここまでをトラックに置く

private:
    void checkUpdate(const std::string& channel);
    void downloadUpdate();
    void applyUpdate();
    void publishUpdate(bool always = false);
    bool updating() const;
    void startExport(const nlohmann::json& request);
    void stepExport();
    void endExport();
    void cancelExport();
    void publishExport(const std::string& error = {}, const std::filesystem::path& done = {});
    void createProject(const nlohmann::json& message);
    void copyMidi(const nlohmann::json& request);  // 範囲を MIDI ファイルにしてコピー
    void openProject(const std::filesystem::path& file);
    void importCakewalk(const std::filesystem::path& file);  // 隣に .dropa を作って開く
    void dropFolders(const std::vector<std::string>& paths);  // 表示中のフォルダへ写す
    void publishCakewalkInfo(const std::filesystem::path& file);
    void createFolder(const std::string& name);
    void pasteProject(const std::filesystem::path& file, bool move);  // 表示中のフォルダへ
    void moveProject(const std::filesystem::path& file, const std::filesystem::path& to);
    void trashProject(const std::filesystem::path& file);
    void revealProject(const std::filesystem::path& file);
    void searchProjects();
    void publishAll();
    void saveByUser();  // 自分で保存した時だけ、結果を通知する
    void browse(const std::filesystem::path& target);
    void goHome();
    void setMetronome(bool on);
    void addTrack();
    void addAudioTrack();
    void setAudioTrack(const nlohmann::json& request);
    void publishPitch(const nlohmann::json& request);
    void setTune(const nlohmann::json& request);
    int keyAt(const Clip& clip, const PitchNote& note) const;
    void editClips(const nlohmann::json& request);
    void midiNote(const nlohmann::json& request);  // 録音中の鍵盤。押した時と離した時
    void toggleRecord(const nlohmann::json& request);
    void publishRecording();
    void removeTrack(int id);
    void moveTracks(const std::vector<int>& ids, int to);  // 並びを保ったまま、残りの中の to 番目へ
    void removeTracks(const std::vector<int>& ids);
    void moveTrack(int id, int to);
    void setBpm(double bpm, bool commit = true);
    void syncTempo(int id);
    void renameTrack(int id, const std::string& name);
    void setNotes(const nlohmann::json& request);
    void setRanges(const nlohmann::json& request);
    bool replaceNotes(const nlohmann::json& request);
    void setChannel(const nlohmann::json& request);
    void setDrum(const nlohmann::json& request);
    void setBass808(const nlohmann::json& request);
    void addEffect(const nlohmann::json& request);
    void removeEffect(const nlohmann::json& request);
    void moveEffect(const nlohmann::json& request);
    void setEffect(const nlohmann::json& request);
    void addSend(const nlohmann::json& request);
    void removeSend(const nlohmann::json& request);
    void setSend(const nlohmann::json& request);
    void setTranspose(const nlohmann::json& request);
    void setAutomationTrack(const nlohmann::json& request);
    void setAutomation(const nlohmann::json& request);
    void setOutput(const nlohmann::json& request);
    void setPeek(const nlohmann::json& request);
    void setRows(const nlohmann::json& request);
    void setSample(const nlohmann::json& request);
    void importAudio(const nlohmann::json& request);  // 曲のファイルの波形を、分けて受け取る
    void setPadMix(const nlohmann::json& request);
    void setPadKnobs(const nlohmann::json& request);
    void setResonator(const nlohmann::json& request);
    void setSwing(const nlohmann::json& request);
    void tuned(bool moved, bool commit);  // 回している途中は音だけ追い、離した時に確定する
    void publishPadWave(const nlohmann::json& request);
    void renamePad(const nlohmann::json& request);
    void removePad(const nlohmann::json& request);
    void splitDrums(const nlohmann::json& request);
    void audition(const nlohmann::json& request);
    void setKnob808(const nlohmann::json& request);
    void setGuitar(const nlohmann::json& request);
    void setGuitarKnob(const nlohmann::json& request);
    void setMaster(const nlohmann::json& request);
    void placeStrips(const nlohmann::json& request);
    void mixChanged(bool commit);  // 引いている間は音だけ、離したら確定する
    void publishMeters();
    void publishWaves();
    void detectKey(int id);  // そのトラックの一番長い曲のキーを調べて、画面へ送る
    void publishAudioChords();  // 曲の波形から読んだ和音(ピアノロールに薄く出す)
    void setCache(const nlohmann::json& request);
    void publishCacheUsage();
    void setAudio(const nlohmann::json& request);
    void listAudio(const nlohmann::json& request);  // 機器の一覧だけ。今の出し方は変えない
    void testSound();  // 出力の確認に、短い音を1つ鳴らす
    void loadAudio();  // 開いた曲の音を先に作り始める
    void resendWaves() { audio_.resetWaves(); }  // 画面を読み直した時
    void changed();  // 曲を変えた後: 履歴に残して反映する
    void apply();    // 保存の予約、音と画面の更新
    void restore(std::optional<Project> project);
    void togglePlay();
    void panic();  // 鳴りっぱなしの音も含めて、全部止める
    void setLoop(double from, double to);
    void seek(double beat);  // 再生位置を移す。停止中も覚えておき、次はそこから鳴らす
    void stopPlayback();
    void publishTransport();
    void publishState();
    void publishFolder();
    void publishPlaces();
    void publishInfo(const std::filesystem::path& file);
    void publishPlugins(const nlohmann::json& request);
    void sendPluginList();
    struct Loaded {
        std::string key;  // 場所と ID
        std::shared_ptr<IInstrument> instrument;
        bool ok = false;  // false は、読めなくて無音の代わりを入れた
        std::shared_ptr<IInstrument> reader;  // 先読み専用にもう1つ読み込んだ同じ音源
        std::uint64_t stamp = 0;              // reader に入れてある状態
        long long readyAt = 0;                // reader が音色を読み終える見込みの時刻
        bool touched = false;                 // 画面を開いた・つまみを回した。そうでなければ写し直さない
    };
    std::uint64_t stampOf(IInstrument& instrument) const;
    Readers readers() const;
    bool refreshReaders();  // 音源の設定が変わっていれば写し直す。作り直しが要れば true
    void syncPlugins();
    // インサートの VST3(EffectPlugins.cpp)
    void syncEffects();
    void forgetEffect(int id, const Loaded& loaded);
    void captureEffects();
    bool exportEffects(EffectPlugins& out);
    void openEffect(const nlohmann::json& r);
    static std::string effectMemory(int id, const std::string& key);
    void forgetPlugin(int id, const Loaded& loaded);
    void capturePlugins();
    void setPlugin(const nlohmann::json& request);
    void openPlugin(const nlohmann::json& request);
    void publishError(const char* where);
    void recover();  // 思わぬ失敗の後: 知らせて、画面を今の状態に合わせ直す

    IProjectStore& store_;
    IViewChannel& view_;
    IAutoSaver& autoSaver_;
    IAudioEngine& audio_;
    bool playing_ = false;
    double startBeat_ = 0.0;  // 停止中の再生位置
    bool metronome_ = true;
    int recordTrack_ = 0;  // 録音中のトラック。0 なら録音していない
    bool midiTake_ = false;  // 録っているのが鍵盤の演奏か
    double takeStart_ = 0.0;
    std::vector<Note> played_, held_;  // 弾き終えた音と、押さえている音(長さは未定)
    void finishNote(int pitch);
    void finishPlaying(int id);
    double loopFrom_ = 0.0, loopTo_ = 0.0;  // 録音中は繰り返しを止めるので、覚えておく
    long long sentBeat_ = -1;
    int sentLoading_ = -1;
    int sentCount_ = 0;  // 数えの残り
    std::vector<Clip> clipboard_;  // 写した録音。始まりは範囲の頭から
    double clipboardSpan_ = 0.0;
    std::vector<Place> places_;
    std::vector<std::filesystem::path> pluginFolders_;  // VST3 の標準の置き場所
    std::filesystem::path folder_;  // 作成画面で表示中のフォルダ
    IErrorLog& log_;
    IUpdater* updater_ = nullptr;
    IPluginHost* plugins_ = nullptr;
    std::map<int, Loaded> loaded_;  // トラックに読み込んだ音源
    std::map<int, Loaded> effects_;  // インサートに読み込んだ VST3(差した ID ごと)
    std::map<std::string, std::pair<std::shared_ptr<const std::string>, std::shared_ptr<const std::string>>> remembered_;
    nlohmann::json pluginList_;  // 画面に出した一覧(調べが進んだら送り直す)
    IFileTrash* trash_ = nullptr;
    IFileReveal* reveal_ = nullptr;
    UpdateStatus sentUpdate_;
    std::unique_ptr<ExportJob> export_;  // 書き出し中だけ
    long long exportAfter_ = 0;          // これより前は始めない(音源の読み込み待ち)
    std::filesystem::path exportFolder_;
    WriterFactory writers_ = [](const std::filesystem::path& file, const std::string& format, int rate, double) {
        return openWav(file, format, rate);
    };
    std::optional<Project> project_;
    History history_;
    bool dirty_ = false;
    bool live_ = false;  // つまみを回している途中の値が、まだ履歴に入っていない
    bool saveFailed_ = false;
    std::vector<float> incoming_;  // 受け取り途中の波形
    std::pair<std::string, NoteFrames> heard_;  // 調べ終えた曲
    std::string chordsSent_;
    int sampleCount_ = 0;  // 読み込んだ音の名前が重ならないようにする
};

}  // namespace dropa
