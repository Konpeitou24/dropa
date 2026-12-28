#pragma once
#include <optional>
#include <string>

namespace dropa {

// GitHub の Releases に置いた公開版の情報
struct Release {
    std::string version;
    std::string url;     // 配布する zip
    std::string sha256;  // zip の内容の照合値(16進の小文字)
};

// releases/latest の返事を読む。このリポジトリの配布物でないもの、照合値がないものは使わない
std::optional<Release> parseRelease(const std::string& json);

// "0.1.12" のような版番号の比較
bool isNewerVersion(const std::string& candidate, const std::string& current);

}  // namespace dropa
