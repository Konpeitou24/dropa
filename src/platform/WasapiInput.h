#pragma once
#include <windows.h>

#include <audioclient.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace dropa::platform {

// 録音の入力(WASAPI 共有)。出力の速さに合わせて取り込む。開いたスレッドで COM を使う
class WasapiInput {
public:
    ~WasapiInput() {
        if (client_) client_->Stop();
    }
    // id が空か無くなっていれば、既定の入力。latencyMs には取り込みの遅れを入れる
    bool open(const std::string& id, int rate, double& latencyMs);
    void read(std::vector<float>& into);  // 届いている分(左右交互)を足す

private:
    Microsoft::WRL::ComPtr<IAudioClient> client_;
    Microsoft::WRL::ComPtr<IAudioCaptureClient> capture_;
};

}  // namespace dropa::platform
