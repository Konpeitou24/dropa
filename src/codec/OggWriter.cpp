// ogg(Vorbis)の書き出し。libogg と libvorbis(BSD)を使う
#include <algorithm>
#include <fstream>
#include <random>

#include <vorbis/vorbisenc.h>

#include "OggWriter.h"

namespace dropa {
namespace {

class OggWriter : public IAudioWriter {
public:
    explicit OggWriter(const std::filesystem::path& file) : out_(file, std::ios::binary | std::ios::trunc) {}
    ~OggWriter() override {
        if (ready_) {
            ogg_stream_clear(&stream_);
            vorbis_block_clear(&block_);
            vorbis_dsp_clear(&state_);
        }
        vorbis_comment_clear(&comment_);
        vorbis_info_clear(&info_);
    }

    bool open(int rate, double quality) {
        vorbis_info_init(&info_);
        vorbis_comment_init(&comment_);
        const float q = static_cast<float>(std::clamp(quality, 0.0, 1.0));
        if (!out_ || vorbis_encode_init_vbr(&info_, 2, rate, q) != 0) return false;
        vorbis_analysis_init(&state_, &info_);
        vorbis_block_init(&state_, &block_);
        ogg_stream_init(&stream_, static_cast<int>(std::random_device{}() & 0x7FFFFFFF));
        ready_ = true;
        ogg_packet head, comments, books;
        vorbis_analysis_headerout(&state_, &comment_, &head, &comments, &books);
        ogg_stream_packetin(&stream_, &head);
        ogg_stream_packetin(&stream_, &comments);
        ogg_stream_packetin(&stream_, &books);
        ogg_page page;
        while (ogg_stream_flush(&stream_, &page)) put(page);
        return out_.good();
    }

    bool write(const float* stereo, int frames) override {
        if (frames <= 0) return out_.good();
        float** buffer = vorbis_analysis_buffer(&state_, frames);
        for (int i = 0; i < frames; ++i) {
            buffer[0][i] = stereo[i * 2];
            buffer[1][i] = stereo[i * 2 + 1];
        }
        vorbis_analysis_wrote(&state_, frames);
        return drain();
    }

    bool close() override {
        vorbis_analysis_wrote(&state_, 0);  // 終わりの印
        const bool ok = drain();
        out_.close();
        return ok && !out_.fail();
    }

private:
    bool drain() {
        while (vorbis_analysis_blockout(&state_, &block_) == 1) {
            vorbis_analysis(&block_, nullptr);
            vorbis_bitrate_addblock(&block_);
            ogg_packet packet;
            while (vorbis_bitrate_flushpacket(&state_, &packet)) {
                ogg_stream_packetin(&stream_, &packet);
                ogg_page page;
                while (ogg_stream_pageout(&stream_, &page)) put(page);
            }
        }
        return out_.good();
    }
    void put(const ogg_page& page) {
        out_.write(reinterpret_cast<const char*>(page.header), page.header_len);
        out_.write(reinterpret_cast<const char*>(page.body), page.body_len);
    }

    std::ofstream out_;
    vorbis_info info_{};
    vorbis_comment comment_{};
    vorbis_dsp_state state_{};
    vorbis_block block_{};
    ogg_stream_state stream_{};
    bool ready_ = false;
};

}  // namespace

std::unique_ptr<IAudioWriter> openAudioFile(const std::filesystem::path& file, const std::string& format, int rate,
                                            double quality) {
    if (format != "ogg") return openWav(file, format, rate);
    auto writer = std::make_unique<OggWriter>(file);
    if (!writer->open(rate, quality)) return nullptr;
    return writer;
}

}  // namespace dropa
