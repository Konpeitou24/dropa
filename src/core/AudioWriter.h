#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace dropa {

// 書き出し先のファイル1つ。左右を交互に並べた音を、順に書く
class IAudioWriter {
public:
    virtual ~IAudioWriter() = default;
    virtual bool write(const float* stereo, int frames) = 0;
    virtual bool close() = 0;  // 書き終える。false は失敗(容量が足りないなど)
};

// format は "wav16" "wav24" "wav32f" "ogg"。開けなければ nullptr。quality は ogg の品質 0〜1
using WriterFactory = std::function<std::unique_ptr<IAudioWriter>(const std::filesystem::path& file, const std::string& format,
                                                                  int rate, double quality)>;

std::unique_ptr<IAudioWriter> openWav(const std::filesystem::path& file, const std::string& format, int rate);

}  // namespace dropa
