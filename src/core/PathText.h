#pragma once
#include <filesystem>
#include <string>

// 画面とのやり取りは UTF-8、ファイル操作は std::filesystem::path で行う(日本語パス対応)
namespace dropa {

inline std::string toUtf8(const std::filesystem::path& path) { return path.u8string(); }
inline std::filesystem::path fromUtf8(const std::string& text) { return std::filesystem::u8path(text); }

}  // namespace dropa
