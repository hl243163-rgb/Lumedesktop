#include "platform/windows/dynamic_island/media_session_selector.h"
#include <cassert>
#include <iostream>
#include <vector>

using namespace lume::platform::windows;

int main() {
    // 1. Paused browser holds GetCurrentSession(), PotPlayer is actively playing -> pick PotPlayer.
    {
        const std::vector<MediaSessionCandidate> list = {
            {L"msedge.exe", false, true, true, true, false},
            {L"smtc:unknown:1", true, false, true, false, false},
        };
        const auto picked = SelectMediaSessionIndex(list);
        assert(picked.has_value() && *picked == 1);
    }
    // 2. Current session is stopped/no title, another session is playing -> pick playing session.
    {
        const std::vector<MediaSessionCandidate> list = {
            {L"chrome.exe", false, false, false, true, false},
            {L"PotPlayerMini64.exe", true, false, true, false, false},
        };
        const auto picked = SelectMediaSessionIndex(list);
        assert(picked.has_value() && *picked == 1);
    }
    // 3. After user pauses PotPlayer (sticky), stay on PotPlayer instead of jumping back to paused browser.
    {
        const std::vector<MediaSessionCandidate> list = {
            {L"msedge.exe", false, true, true, true, false},
            {L"PotPlayerMini64.exe", false, true, true, false, false},
        };
        const auto picked = SelectMediaSessionIndex(list, L"PotPlayerMini64.exe");
        assert(picked.has_value() && *picked == 1);
    }
    // 4. If browser starts playing while PotPlayer is paused, switch to playing browser.
    {
        const std::vector<MediaSessionCandidate> list = {
            {L"msedge.exe", true, false, true, true, false},
            {L"PotPlayerMini64.exe", false, true, true, false, false},
        };
        const auto picked = SelectMediaSessionIndex(list, L"PotPlayerMini64.exe");
        assert(picked.has_value() && *picked == 0);
    }
    // 5. Own Lume processes are always excluded from external SMTC sessions.
    {
        assert(IsOwnLumeMediaApp(L"LumeShell.exe"));
        assert(IsOwnLumeMediaApp(L"D:\\Lume\\LumeMusicHost.exe"));
        assert(!IsOwnLumeMediaApp(L"PotPlayerMini64.exe"));
        assert(!IsOwnLumeMediaApp(L""));
        const std::vector<MediaSessionCandidate> list = {
            {L"LumeShell.exe", true, false, true, true, true},
            {L"PotPlayerMini64.exe", false, true, true, false, false},
        };
        const auto picked = SelectMediaSessionIndex(list);
        assert(picked.has_value() && *picked == 1);
    }
    // 6. Whitespace trimming helper.
    assert(TrimMediaText(L"  movie.mkv \t\n") == L"movie.mkv");
    assert(TrimMediaText(L"   ").empty());
    std::cout << "media_session_selector_test ok\n";
    return 0;
}
