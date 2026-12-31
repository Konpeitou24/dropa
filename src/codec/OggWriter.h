#pragma once
#include "../core/AudioWriter.h"

namespace dropa {

// WAV に加えて ogg(Vorbis)も開ける WriterFactory
std::unique_ptr<IAudioWriter> openAudioFile(const std::filesystem::path& file, const std::string& format, int rate,
                                            double quality);

}  // namespace dropa
