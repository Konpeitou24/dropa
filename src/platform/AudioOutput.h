#pragma once
// 出力先1つ分。開いたスレッドで pump を回し続ける。WASAPI と ASIO がある
#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../core/AudioConfig.h"

namespace dropa::platform {

// 左右が交互に並ぶ frames 個分を書いてもらう。音声のスレッドから呼ぶ
using Render = std::function<void(float* stereo, int frames)>;

class AudioOutput {
public:
    virtual ~AudioOutput() = default;  // 鳴らすのをやめて閉じる
    // 開いて鳴らし始める。status には実際の設定と、選べる値を入れる
    virtual bool open(const AudioConfig& config, Render render, AudioStatus& status) = 0;
    // 最大 milliseconds 待って、頼まれた分を書く。false なら壊れたので開き直す
    virtual bool pump(DWORD milliseconds) = 0;
    virtual void showPanel() {}  // 機器の設定画面
    // 録音の入力を開く。戻り値はチャンネル数(開けなければ 0)。latencyMs には入力の遅れを入れる
    virtual int openInput(const AudioConfig&, double& /*latencyMs*/) { return 0; }
    virtual void closeInput() {}
    virtual void readInput(std::vector<float>&) {}  // render の中から。届いた分を足す
};

std::unique_ptr<AudioOutput> makeWasapiOutput(bool exclusive);
std::unique_ptr<AudioOutput> makeAsioOutput();
std::vector<AudioPlace> wasapiDevices(bool capture);
std::vector<AudioPlace> asioDrivers();

// 待ちながら、このスレッドに届いた窓のメッセージを配る(ドライバが使う)。true なら event が来た
bool waitAndDispatch(HANDLE event, DWORD milliseconds);
std::string utf8(const wchar_t* text);
std::wstring wide(const std::string& text);

}  // namespace dropa::platform
