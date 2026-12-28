#include "Release.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

#include <nlohmann/json.hpp>

namespace dropa {
namespace {

constexpr const char* kAsset = "Dropa-win64.zip";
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

}  // namespace

std::optional<Release> parseRelease(const std::string& text) {
    try {
        const auto document = nlohmann::json::parse(text);
        std::string version = document.at("tag_name").get<std::string>();
        if (!version.empty() && version.front() == 'v') version.erase(0, 1);
        if (numbers(version).empty()) return std::nullopt;
        for (const auto& asset : document.at("assets")) {
            if (asset.at("name") != kAsset) continue;
            const std::string url = asset.at("browser_download_url").get<std::string>();
            const std::string digest = asset.value("digest", "");
            if (url.rfind(kDownloads, 0) != 0 || digest.rfind("sha256:", 0) != 0) return std::nullopt;
            const std::string sha256 = digest.substr(7);
            if (!isSha256(sha256)) return std::nullopt;
            return Release{version, url, sha256};
        }
    } catch (const nlohmann::json::exception&) {
    }
    return std::nullopt;
}

bool isNewerVersion(const std::string& candidate, const std::string& current) {
    const auto next = numbers(candidate), now = numbers(current);
    return !next.empty() && !now.empty() && next > now;
}

}  // namespace dropa
