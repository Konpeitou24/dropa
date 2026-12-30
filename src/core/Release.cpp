#include "Release.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <tuple>
#include <vector>

#include <nlohmann/json.hpp>

namespace dropa {
namespace {

// 配る zip の名前は版の番号入り(Dropa-0.1.0-early.3-win64.zip)
std::string assetName(const std::string& version) { return "Dropa-" + version + "-win64.zip"; }
constexpr const char* kDownloads = "https://github.com/Konpeitou24/dropa/releases/download/";

std::vector<long> numbers(const std::string& version) {
    std::vector<long> parts;
    std::stringstream stream(version);
    for (std::string part; std::getline(stream, part, '.');) {
        if (part.empty() || part.size() > 8 ||
            !std::all_of(part.begin(), part.end(), [](unsigned char c) { return std::isdigit(c); })) {
            return {};
        }
        parts.push_back(std::stol(part));
    }
    return parts;
}

bool isSha256(const std::string& text) {
    return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// 版番号を分けたもの。並びは「番号 → 印なしが上 → 通し番号」
struct Version {
    std::vector<long> core;
    std::string label;  // "" "early" "develop"
    long build = 0;

    auto key() const { return std::make_tuple(core, label.empty(), build); }
};

std::optional<Version> readVersion(const std::string& text) {
    Version version;
    const std::size_t dash = text.find('-');
    version.core = numbers(text.substr(0, dash));
    if (version.core.empty()) return std::nullopt;
    if (dash == std::string::npos) return version;
    const std::size_t dot = text.find('.', dash);
    if (dot == std::string::npos) return std::nullopt;
    version.label = text.substr(dash + 1, dot - dash - 1);
    const auto build = numbers(text.substr(dot + 1));
    if ((version.label != "early" && version.label != "develop") || build.size() != 1) return std::nullopt;
    version.build = build.front();
    return version;
}

std::optional<Release> readRelease(const nlohmann::json& document) {
    std::string version = document.at("tag_name").get<std::string>();
    if (!version.empty() && version.front() == 'v') version.erase(0, 1);
    if (!readVersion(version) || document.value("draft", false)) return std::nullopt;
    for (const auto& asset : document.at("assets")) {
        if (asset.at("name") != assetName(version)) continue;
        const std::string url = asset.at("browser_download_url").get<std::string>();
        const std::string digest = asset.value("digest", "");
        if (url.rfind(kDownloads, 0) != 0 || digest.rfind("sha256:", 0) != 0) return std::nullopt;
        const std::string sha256 = digest.substr(7);
        if (!isSha256(sha256)) return std::nullopt;
        const auto body = document.find("body");
        const bool written = body != document.end() && body->is_string();
        return Release{version, url, sha256, written ? body->get<std::string>() : std::string()};
    }
    return std::nullopt;
}

}  // namespace

Channel channelFrom(std::string_view name) {
    return name == "dev" ? Channel::Dev : name == "early" ? Channel::Early : Channel::Stable;
}

std::optional<Release> parseRelease(const std::string& text) {
    try {
        return readRelease(nlohmann::json::parse(text));
    } catch (const nlohmann::json::exception&) {
    }
    return std::nullopt;
}

std::optional<Release> pickRelease(const std::string& text, Channel channel) {
    std::optional<Release> best;
    try {
        for (const auto& document : nlohmann::json::parse(text)) {
            const auto release = readRelease(document);
            if (!release) continue;
            const std::string label = readVersion(release->version)->label;
            if (label == "develop" && channel != Channel::Dev) continue;
            if (label == "early" && channel == Channel::Stable) continue;
            if (!best || isNewerVersion(release->version, best->version)) best = release;
        }
    } catch (const nlohmann::json::exception&) {
    }
    return best;
}

bool isNewerVersion(const std::string& candidate, const std::string& current) {
    const auto next = readVersion(candidate), now = readVersion(current);
    return next && now && next->key() > now->key();
}

}  // namespace dropa
