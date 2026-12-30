#pragma once
#include <memory>
#include <string>
#include <vector>

namespace dropa {

// サンプラーに読み込んだ音。中身は変えないので、元に戻す用の写しとも共有できる
struct Sample {
    std::string id;    // .dropa の中のファイル名にもなる(英数字と - だけ)
    std::string name;  // 読み込んだ元のファイル名(UTF-8)
    int rate = 48000;
    int channels = 1;
    std::vector<float> data;  // 左右は交互
};
using SamplePtr = std::shared_ptr<const Sample>;

}  // namespace dropa
