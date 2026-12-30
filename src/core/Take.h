#pragma once
#include <cstdint>
#include <vector>

namespace dropa {

// 録音した1回分
struct Take {
    double start = -1.0;  // 曲の位置(拍)。0 未満はまだ始まっていない
    int rate = 48000, channels = 2;
    std::vector<float> data;  // 左右は交互
};

// 録音中の様子
struct Progress {
    double start = -1.0;
    double seconds = 0.0;
    std::vector<std::uint8_t> peaks;  // 前回から増えた分
};

}  // namespace dropa
