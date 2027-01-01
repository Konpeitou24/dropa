#include "PluginCatalog.h"

#include <algorithm>
#include <cwctype>
#include <set>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace dropa {
namespace {

constexpr int kDepth = 8;                // メーカーごとの入れ子を見る深さ
constexpr std::size_t kVisitMax = 20000;  // ドライブ全体などを指定されても、止まらなくならないように

std::wstring lower(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return text;
}

}  // namespace

// 相対の指定は同梱の物。場所が変わって無くなった物も、同じ名前が同梱にあればそれを使う
fs::path locatePlugin(const fs::path& saved, const fs::path& bundled) {
    if (bundled.empty()) return saved;
    if (saved.is_relative()) return bundled / saved;
    std::error_code error;
    const fs::path moved = bundled / saved.filename();
    return !fs::exists(saved, error) && fs::exists(moved, error) ? moved : saved;
}

PluginScan scanPlugins(const std::vector<fs::path>& folders) {
    PluginScan scan;
    std::set<std::wstring> seen;
    std::size_t visited = 0;
    for (const fs::path& folder : folders) {
        std::error_code error;
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, error);
        if (error) {
            scan.missing.push_back(folder);
            continue;
        }
        for (const fs::recursive_directory_iterator end; it != end && visited < kVisitMax; it.increment(error), ++visited) {
            if (error) break;  // 途中で読めなくなったら、そこまでの分を返す
            const fs::path& path = it->path();
            if (lower(path.extension().wstring()) == L".vst3") {
                it.disable_recursion_pending();  // まとめたフォルダの中にある本体は数えない
                if (seen.insert(lower(path.wstring())).second) scan.plugins.push_back({path, folder});
            } else if (it.depth() >= kDepth) {
                it.disable_recursion_pending();
            }
        }
    }
    std::sort(scan.plugins.begin(), scan.plugins.end(), [](const PluginFile& a, const PluginFile& b) {
        return lower(a.path.stem().wstring()) < lower(b.path.stem().wstring());
    });
    return scan;
}

}  // namespace dropa
