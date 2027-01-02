#include "ProjectArchive.h"

#include <cstdio>
#include <memory>
#include <string>

#include "Alive.h"
#include "PathText.h"
#include "miniz.h"

namespace fs = std::filesystem;

namespace dropa::archive {
namespace {

using File = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

File openFile(const fs::path& path, bool write) {
#ifdef _WIN32
    std::FILE* file = nullptr;
    _wfopen_s(&file, path.c_str(), write ? L"wb" : L"rb");
#else
    std::FILE* file = std::fopen(path.c_str(), write ? "wb" : "rb");
#endif
    return File(file, [](std::FILE* f) { return f ? std::fclose(f) : 0; });
}

bool isSafeName(const std::string& name) {
    if (name.empty() || name.front() == '/' || name.find(':') != std::string::npos ||
        name.find('\\') != std::string::npos) {
        return false;
    }
    for (const fs::path& part : fromUtf8(name)) {
        if (part == "..") return false;
    }
    return true;
}

bool addFolder(mz_zip_archive& zip, const fs::path& folder) {
    std::error_code error;
    fs::recursive_directory_iterator it(folder, error), end;
    for (; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file()) continue;
        alive();
        const std::string name = it->path().lexically_relative(folder).generic_u8string();
        const auto size = it->file_size();
        File source = openFile(it->path(), false);
        // 曲の中の生の波形はほとんど縮まないので、圧縮せずにそのまま入れる(長い曲でも保存が止まらない)
        const mz_uint level = it->path().extension() == ".f32" ? MZ_NO_COMPRESSION : MZ_BEST_SPEED;
        if (!source || !mz_zip_writer_add_cfile(&zip, name.c_str(), source.get(), size, nullptr,
                                                 nullptr, 0, level, nullptr, 0, nullptr, 0)) {
            return false;
        }
    }
    return !error;
}

}  // namespace

bool pack(const fs::path& folder, const fs::path& file) {
    fs::path temporary = file;
    temporary += ".tmp";
    bool ok = false;
    {
        File out = openFile(temporary, true);
        if (!out) return false;
        mz_zip_archive zip{};
        if (!mz_zip_writer_init_cfile(&zip, out.get(), 0)) return false;
        ok = addFolder(zip, folder) && mz_zip_writer_finalize_archive(&zip);
        ok = mz_zip_writer_end(&zip) && ok;
        ok = std::fflush(out.get()) == 0 && ok;
    }
    // 書き終えてから置き換えるので、途中で落ちても元のファイルは残る
    std::error_code error;
    if (ok) fs::rename(temporary, file, error);
    if (!ok || error) {
        fs::remove(temporary, error);
        return false;
    }
    return true;
}

bool unpack(const fs::path& file, const fs::path& folder) {
    // 小さく見えて、開くと桁違いに膨らむファイルは開かない
    constexpr mz_uint kMaxFiles = 20000;
    constexpr mz_uint64 kMaxBytes = 8ull * 1024 * 1024 * 1024;
    mz_uint64 total = 0;
    std::error_code error;
    const auto size = fs::file_size(file, error);
    File in = openFile(file, false);
    if (error || !in) return false;

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_cfile(&zip, in.get(), size, 0)) return false;

    bool ok = true;
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    ok = count <= kMaxFiles;
    for (mz_uint i = 0; ok && i < count; ++i) {
        mz_zip_archive_file_stat stat;
        ok = mz_zip_reader_file_stat(&zip, i, &stat) && isSafeName(stat.m_filename);
        if (!ok || stat.m_is_directory) continue;
        ok = stat.m_uncomp_size <= kMaxBytes - total;
        if (!ok) break;
        total += stat.m_uncomp_size;
        alive();
        const fs::path target = folder / fromUtf8(stat.m_filename);
        fs::create_directories(target.parent_path(), error);
        File out = openFile(target, true);
        ok = out && mz_zip_reader_extract_to_cfile(&zip, i, out.get(), 0);
    }
    mz_zip_reader_end(&zip);
    return ok;
}

std::optional<std::string> readText(const fs::path& file, const char* name) {
    std::error_code error;
    const auto size = fs::file_size(file, error);
    File in = openFile(file, false);
    if (error || !in) return std::nullopt;

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_cfile(&zip, in.get(), size, 0)) return std::nullopt;
    std::size_t length = 0;
    void* data = mz_zip_reader_extract_file_to_heap(&zip, name, &length, 0);
    std::optional<std::string> text;
    if (data) text.emplace(static_cast<const char*>(data), length);
    mz_free(data);
    mz_zip_reader_end(&zip);
    return text;
}

}  // namespace dropa::archive
