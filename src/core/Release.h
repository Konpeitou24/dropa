#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace dropa {

// GitHub の Releases に置いた公開版の情報
struct Release {
    std::string version;
    std::string url;     // 配布する zip
    std::string sha256;  // zip の内容の照合値(16進の小文字)
    std::string notes;   // 公開ページの説明文(変更点)
};

// 利用者が選ぶ版の種類。版番号の印で分ける(0.1.0 = 安定版、-early.N = アーリーアクセス版、-develop.N = 開発者版)
enum class Channel { Stable, Early, Dev };

Channel channelFrom(std::string_view name);  // "early" "dev" 以外は安定版

// releases(一覧)の返事から、その種類で受け取れるいちばん新しい版を選ぶ
std::optional<Release> pickRelease(const std::string& json, Channel channel);

// releases/latest の返事を読む。このリポジトリの配布物でないもの、照合値がないものは使わない
std::optional<Release> parseRelease(const std::string& json);

// 版番号の比較。"0.1.0" は同じ番号の印付きより新しく、印付き同士は通し番号(末尾の N)で比べる
bool isNewerVersion(const std::string& candidate, const std::string& current);

}  // namespace dropa
