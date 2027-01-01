#pragma once
#include <filesystem>
#include <string>

#include "Sample.h"

namespace dropa {

// WAV(16/24/32bit の整数と 32bit 小数、1か2チャンネル)を読む。読めなければ nullptr
SamplePtr readWav(const std::filesystem::path& file, const std::string& name);

}  // namespace dropa
