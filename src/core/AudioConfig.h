#pragma once
#include <string>
#include <vector>

namespace dropa {

// 音の出し方の設定。mode は "shared"(WASAPI 共有)/ "exclusive"(WASAPI 排他)/ "asio"
struct AudioConfig {
    std::string mode = "shared";
    std::string device;  // 出力の id。空なら既定の機器
    std::string input;   // 入力の id。録音はまだできないので、覚えるだけ
    int rate = 0;        // 0 はおまかせ
    int frames = 0;      // バッファのサンプル数。0 はおまかせ
};

struct AudioPlace {
    std::string id, name;
};

// 開いてみた結果と、選べるもの
struct AudioStatus {
    std::string mode, device;
    bool ok = false;
    int rate = 0;
    int frames = 0;
    double latencyMs = 0.0;
    double inputLatencyMs = 0.0;  // 分からなければ 0
    std::vector<AudioPlace> outputs, inputs;
    std::vector<int> rates, sizes;
};

}  // namespace dropa
