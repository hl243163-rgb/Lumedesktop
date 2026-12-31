#include "platform/windows/dynamic_island/system_media_session.h"
#include "platform/windows/dynamic_island/media_session_selector.h"
#include "platform/windows/dynamic_island/media_timeline.h"
#include <windows.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <wincrypt.h>
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace lume::platform::windows {
namespace {
using namespace winrt::Windows::Media::Control;
std::wstring Safe(winrt::hstring value) { return value.c_str() ? std::wstring(value.c_str()) : std::wstring{}; }
std::string Thumbnail(GlobalSystemMediaTransportControlsSessionMediaProperties const& properties) {
    try {
        auto reference = properties.Thumbnail();
        if (!reference) return {};
        auto stream = reference.OpenReadAsync().get();
        // Some players report Size() 0 for their thumbnail stream; read in chunks.
        auto reader = winrt::Windows::Storage::Streams::DataReader(stream.GetInputStreamAt(0));
        reader.InputStreamOptions(winrt::Windows::Storage::Streams::InputStreamOptions::Partial);
        std::vector<std::uint8_t> bytes;
        for (;;) {
            const auto count = reader.LoadAsync(64 * 1024).get();
            if (!count) break;
            const auto offset = bytes.size();
            if (offset + count > 2 * 1024 * 1024) return {};
            bytes.resize(offset + count);
            reader.ReadBytes(winrt::array_view<std::uint8_t>(bytes.data() + offset, bytes.data() + offset + count));
        }
        if (bytes.size() < 8) return {};
        DWORD encoded = 0;
        if (!CryptBinaryToStringA(bytes.data(), static_cast<DWORD>(bytes.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
                                  nullptr, &encoded))
            return {};
        std::string text(encoded, '\0');
        if (!CryptBinaryToStringA(bytes.data(), static_cast<DWORD>(bytes.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
                                  text.data(), &encoded))
            return {};
        text.resize(encoded);
        const bool png = bytes[0] == 0x89 && bytes[1] == 'P';
        return std::string(png ? "data:image/png;base64," : "data:image/jpeg;base64,") + text;
    } catch (...) { return {}; }
}
}  // namespace

// Windows media sessions are queried on a private MTA worker: the WinRT calls
// block, and must never stall the UI thread or a game's input.
struct SystemMediaSession::Impl {
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<dynamic_island::Media> latest;
    struct Request { dynamic_island::Action action; int play = -1; };  // play: -1 toggle, 0 pause, 1 play
    std::deque<Request> controls;
    // After a control the player changes state within a few hundred ms:
    // read every 100 ms for a while so the island confirms it at once.
    ULONGLONG fastUntil = 0;
    bool stop = false, done = false;
    // Queries run only while the island asks for snapshots (it is enabled).
    ULONGLONG requested = 0;
    ULONGLONG latestAt = 0;  // when latest was read

    void Run() {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        {
            GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
            std::wstring stickyKey;
            std::wstring artworkKey;
            std::string artwork;
            for (;;) {
                std::deque<Request> pending;
                {
                    std::unique_lock lock(mutex);
                    const auto interval = GetTickCount64() < fastUntil ? std::chrono::milliseconds(100) : std::chrono::milliseconds(1000);
                    wake.wait_for(lock, interval, [this] { return stop || !controls.empty(); });
                    if (stop) break;
                    pending.swap(controls);
                    if (pending.empty() && GetTickCount64() - requested > 3000) {
                        latest.reset();
                        stickyKey.clear();
                        continue;
                    }
                }
                try {
                    if (!manager) manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
                    auto entries = CollectSessions(manager);
                    auto chosenIndex = SelectEntry(entries, stickyKey);
                    if (!pending.empty() && chosenIndex) {
                        auto targetSession = entries[*chosenIndex].session;
                        stickyKey = entries[*chosenIndex].candidate.key;
                        for (const auto& request : pending) {
                            try { Control(targetSession, request); } catch (...) {}
                        }
                        { std::lock_guard lock(mutex); fastUntil = GetTickCount64() + 1500; }
                        entries = CollectSessions(manager);
                        chosenIndex = SelectEntry(entries, stickyKey);
                    }
                    std::optional<dynamic_island::Media> media;
                    if (chosenIndex) {
                        const auto& chosen = entries[*chosenIndex];
                        stickyKey = chosen.candidate.key;
                        media = BuildMedia(chosen, artworkKey, artwork);
                    } else {
                        stickyKey.clear();
                    }
                    std::lock_guard lock(mutex);
                    latest = std::move(media);
                    latestAt = GetTickCount64();
                } catch (...) {
                    manager = nullptr;
                    stickyKey.clear();
                    std::lock_guard lock(mutex);
                    latest.reset();
                }
            }
        }
        winrt::uninit_apartment();
    }

    struct SessionEntry {
        GlobalSystemMediaTransportControlsSession session{nullptr};
        GlobalSystemMediaTransportControlsSessionMediaProperties properties{nullptr};
        GlobalSystemMediaTransportControlsSessionTimelineProperties timeline{nullptr};
        MediaSessionCandidate candidate;
        std::wstring rawAppId;
        std::wstring title;
        std::wstring artist;
    };

    static std::vector<SessionEntry> CollectSessions(
        const GlobalSystemMediaTransportControlsSessionManager& manager) {
        std::vector<SessionEntry> entries;
        if (!manager) return entries;
        using Status = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
        GlobalSystemMediaTransportControlsSession current{nullptr};
        std::wstring currentAppId;
        try {
            current = manager.GetCurrentSession();
            if (current) currentAppId = Safe(current.SourceAppUserModelId());
        } catch (...) { current = nullptr; }

        std::vector<GlobalSystemMediaTransportControlsSession> rawSessions;
        try {
            const auto list = manager.GetSessions();
            if (list) {
                const auto count = list.Size();
                rawSessions.reserve(count);
                for (uint32_t i = 0; i < count; ++i) {
                    if (auto item = list.GetAt(i)) rawSessions.push_back(std::move(item));
                }
            }
        } catch (...) {}
        if (rawSessions.empty() && current) rawSessions.push_back(current);

        for (std::size_t idx = 0; idx < rawSessions.size(); ++idx) {
            const auto& session = rawSessions[idx];
            if (!session) continue;
            try {
                const auto playback = session.GetPlaybackInfo();
                if (!playback) continue;
                const auto status = playback.PlaybackStatus();
                if (status != Status::Playing && status != Status::Paused) continue;
                const auto appId = Safe(session.SourceAppUserModelId());
                const bool isOwn = IsOwnLumeMediaApp(appId);
                if (isOwn) continue;
                const auto properties = session.TryGetMediaPropertiesAsync().get();
                if (!properties) continue;
                auto title = TrimMediaText(Safe(properties.Title()));
                if (title.empty()) title = TrimMediaText(Safe(properties.Subtitle()));
                if (title.empty()) title = TrimMediaText(Safe(properties.AlbumTitle()));
                if (title.empty()) continue;
                auto artist = TrimMediaText(Safe(properties.Artist()));
                if (artist.empty()) artist = TrimMediaText(Safe(properties.AlbumArtist()));
                const auto timeline = session.GetTimelineProperties();
                bool isCurrent = false;
                if (current) {
                    try { isCurrent = (session == current); } catch (...) {}
                    if (!isCurrent && !currentAppId.empty() && appId == currentAppId) isCurrent = true;
                }
                SessionEntry entry;
                entry.session = session;
                entry.properties = properties;
                entry.timeline = timeline;
                entry.rawAppId = appId;
                entry.title = std::move(title);
                entry.artist = std::move(artist);
                entry.candidate.key = appId.empty() ? (L"smtc:unknown:" + std::to_wstring(idx)) : appId;
                entry.candidate.playing = (status == Status::Playing);
                entry.candidate.paused = (status == Status::Paused);
                entry.candidate.hasTitle = true;
                entry.candidate.isCurrent = isCurrent;
                entry.candidate.isOwnApp = false;
                entries.push_back(std::move(entry));
            } catch (...) {
                // One disconnected or throwing SMTC session must not suppress other live players.
                continue;
            }
        }
        return entries;
    }

    static std::optional<std::size_t> SelectEntry(const std::vector<SessionEntry>& entries,
                                                  std::wstring_view stickyKey) {
        std::vector<MediaSessionCandidate> candidates;
        candidates.reserve(entries.size());
        for (const auto& entry : entries) candidates.push_back(entry.candidate);
        return SelectMediaSessionIndex(candidates, stickyKey);
    }

    static std::optional<dynamic_island::Media> BuildMedia(const SessionEntry& entry,
                                                           std::wstring& artworkKey,
                                                           std::string& artwork) {
        dynamic_island::Media media;
        const std::wstring& appKey = entry.rawAppId.empty() ? entry.candidate.key : entry.rawAppId;
        media.session = std::hash<std::wstring>{}(appKey);
        if (!entry.rawAppId.empty() && entry.rawAppId.size() < 1024) {
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, entry.rawAppId.data(),
                static_cast<int>(entry.rawAppId.size()), nullptr, 0, nullptr, nullptr);
            media.app.resize(bytes > 0 ? static_cast<std::size_t>(bytes) : 0);
            if (bytes > 0)
                WideCharToMultiByte(CP_UTF8, 0, entry.rawAppId.data(),
                    static_cast<int>(entry.rawAppId.size()), media.app.data(), bytes, nullptr, nullptr);
        }
        if (media.app.empty()) media.app = "smtc:unknown";
        media.title = entry.title;
        media.artist = entry.artist;
        media.available = !media.title.empty();
        if (!media.available) return {};
        media.id = "system:" + std::to_string(media.session) + ":" + std::to_string(std::hash<std::wstring>{}(media.title));
        // Artwork is read once per track (players may publish it late, so retry while missing).
        const auto key = appKey + L"\n" + media.title + L"\n" + media.artist;
        if (key != artworkKey || artwork.empty()) { artworkKey = key; artwork = Thumbnail(entry.properties); }
        media.artwork = artwork;
        media.playing = entry.candidate.playing;
        if (entry.timeline) {
            const auto reading = ReadMediaTimeline(
                std::chrono::duration<double>(entry.timeline.EndTime() - entry.timeline.StartTime()).count(),
                std::chrono::duration<double>(entry.timeline.Position() - entry.timeline.StartTime()).count(),
                std::chrono::duration<double>(winrt::clock::now() - entry.timeline.LastUpdatedTime()).count(),
                entry.timeline.LastUpdatedTime().time_since_epoch().count() > 0, media.playing);
            media.duration = reading.duration;
            media.position = reading.position;
            media.positionKnown = reading.known;
        }
        return media;
    }

    static void Control(const GlobalSystemMediaTransportControlsSession& session, const Request& request) {
        if (!session) return;
        using dynamic_island::Action;
        using Status = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
        const auto action = request.action;
        if (action == Action::Toggle) {
            const auto playback = session.GetPlaybackInfo();
            const auto status = playback ? playback.PlaybackStatus() : Status::Closed;
            const bool isPlaying = status == Status::Playing;
            const bool wantPlay = request.play >= 0 ? request.play == 1 : !isPlaying;
            bool handled = false;
            if (wantPlay) handled = session.TryPlayAsync().get();
            else handled = session.TryPauseAsync().get();
            if (!handled && wantPlay != isPlaying) {
                const auto controls = playback ? playback.Controls() : nullptr;
                if (!controls || controls.IsPlayPauseToggleEnabled())
                    session.TryTogglePlayPauseAsync().get();
            }
        } else if (action == Action::Previous) session.TrySkipPreviousAsync().get();
        else if (action == Action::Next) session.TrySkipNextAsync().get();
    }
};

SystemMediaSession::SystemMediaSession() : impl_(std::make_shared<Impl>()) {
    worker_ = std::thread([state = impl_] {
        state->Run();
        { std::lock_guard lock(state->mutex); state->done = true; }
        state->wake.notify_all();
    });
}
SystemMediaSession::~SystemMediaSession() {
    std::unique_lock lock(impl_->mutex);
    impl_->stop = true;
    impl_->wake.notify_all();
    // WinRT media calls have no timeout. If the media service hangs, leave the
    // worker (it owns its state) rather than stall exit.
    const bool finished = impl_->wake.wait_for(lock, std::chrono::milliseconds(1500), [this] { return impl_->done; });
    lock.unlock();
    if (finished) worker_.join();
    else worker_.detach();
}
std::optional<dynamic_island::Media> SystemMediaSession::Snapshot() {
    std::lock_guard lock(impl_->mutex);
    impl_->requested = GetTickCount64();
    auto media = impl_->latest;
    // Read up to a second ago: carry a playing position forward to now.
    if (media && media->playing && media->positionKnown)
        media->position = std::min(media->duration > 0 ? media->duration : 604800.0,
            media->position + static_cast<double>(impl_->requested - impl_->latestAt) / 1000);
    // QQ Music and the like publish no timeline: read it from their window.
    if (media && !media->positionKnown)
        if (const auto reading = position_.Read(media->app, media->title, media->playing)) {
            media->position = reading->position;
            media->duration = reading->duration;
            media->positionKnown = true;
        }
    return media;
}
void SystemMediaSession::Control(dynamic_island::Action action) {
    { std::lock_guard lock(impl_->mutex);
      if(impl_->stop||impl_->controls.size()>=32)return;
      impl_->controls.push_back({action, -1}); }
    impl_->wake.notify_all();
}
void SystemMediaSession::SetPlaying(bool playing) {
    { std::lock_guard lock(impl_->mutex);
      if(impl_->stop)return;
      if(!impl_->controls.empty()&&impl_->controls.back().play!=-1)impl_->controls.back().play=playing?1:0;
      else if(impl_->controls.size()<32)impl_->controls.push_back({dynamic_island::Action::Toggle, playing ? 1 : 0}); }
    impl_->wake.notify_all();
}
}
