#pragma once
#include <algorithm>
#include <cstddef>
#include <cwctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lume::platform::windows {

struct MediaSessionCandidate {
    std::wstring key;
    bool playing = false;
    bool paused = false;
    bool hasTitle = false;
    bool isCurrent = false;
    bool isOwnApp = false;
};

inline std::wstring TrimMediaText(std::wstring_view text) {
    std::size_t start = 0;
    while (start < text.size() && std::iswspace(text[start])) ++start;
    std::size_t end = text.size();
    while (end > start && std::iswspace(text[end - 1])) --end;
    return std::wstring(text.substr(start, end - start));
}

inline bool IsOwnLumeMediaApp(std::wstring_view appId) {
    if (appId.empty()) return false;
    std::wstring lower(appId);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    const auto slash = lower.find_last_of(L"\\/");
    const std::wstring_view leaf = slash == std::wstring::npos
        ? std::wstring_view(lower)
        : std::wstring_view(lower).substr(slash + 1);
    return leaf == L"lumeshell.exe" || leaf == L"lumemusichost.exe" ||
           leaf == L"lumemusicproviderhost.exe" ||
           lower.find(L"lume.desktop") != std::wstring::npos ||
           lower.find(L"lumedesktop") != std::wstring::npos;
}

inline std::optional<std::size_t> SelectMediaSessionIndex(
    const std::vector<MediaSessionCandidate>& candidates,
    std::wstring_view stickyKey = {}) {
    auto rank = [&](const MediaSessionCandidate& c) -> int {
        if (c.isOwnApp || !c.hasTitle || (!c.playing && !c.paused)) return 0;
        const bool isSticky = !stickyKey.empty() && c.key == stickyKey;
        if (c.playing && c.isCurrent) return 6;
        if (c.playing && isSticky) return 5;
        if (c.playing) return 4;
        if (c.paused && isSticky) return 3;
        if (c.paused && c.isCurrent) return 2;
        return 1;
    };
    std::optional<std::size_t> best;
    int bestRank = 0;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const int r = rank(candidates[i]);
        if (r > bestRank) {
            bestRank = r;
            best = i;
        }
    }
    return best;
}

}  // namespace lume::platform::windows
