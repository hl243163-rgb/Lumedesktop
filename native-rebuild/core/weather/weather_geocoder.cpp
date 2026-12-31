#include "core/weather/weather_geocoder.h"
#include "core/weather/weather_places.h"
#include "vendor/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace lume::weather {
namespace {
using Json = nlohmann::json;

std::string TrimUtf8(std::string_view text) {
    std::size_t start = 0;
    while (start < text.size() && static_cast<unsigned char>(text[start]) <= 32) ++start;
    std::size_t end = text.size();
    while (end > start && static_cast<unsigned char>(text[end - 1]) <= 32) --end;
    return std::string(text.substr(start, end - start));
}

std::string LowerAscii(std::string_view text) {
    std::string out(text);
    for (auto& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string UrlEncode(std::string_view text) {
    std::string out;
    out.reserve(text.size() * 3);
    for (unsigned char c : text) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(c));
        } else {
            char buf[4]{};
            std::snprintf(buf, sizeof(buf), "%%%02X", c);
            out.append(buf, 3);
        }
    }
    return out;
}

std::string CleanField(const Json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return {};
    auto s = SimplifyWeatherPlaceName(TrimUtf8(it->get<std::string>()));
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127 || c == '|'; }), s.end());
    if (s.size() > 96) s.clear();
    return s;
}

bool DuplicateMatch(const std::vector<CitySearchMatch>& list, const CitySearchMatch& item) {
    for (const auto& existing : list) {
        if (existing.id == item.id) return true;
        if (existing.name == item.name &&
            std::abs(existing.latitude - item.latitude) < 0.25 &&
            std::abs(existing.longitude - item.longitude) < 0.25) {
            return true;
        }
    }
    return false;
}

}  // namespace

CitySearchResult SearchWeatherCities(const HttpTransport& transport,
                                     std::string_view rawQuery,
                                     const Cancellation& cancel,
                                     std::string_view fallbackTimezone) {
    CitySearchResult output;
    if (cancel.Cancelled()) { output.error = "cancelled"; return output; }
    const auto query = TrimUtf8(rawQuery);
    if (query.empty() || query.size() > 96 ||
        std::any_of(query.begin(), query.end(), [](unsigned char c) { return c < 32 || c == 127; })) {
        output.error = "invalid";
        return output;
    }

    const auto lowerQuery = LowerAscii(query);
    for (const auto& city : Cities()) {
        const std::string_view name(city.name);
        const std::string_view id(city.id);
        if (name.find(query) != std::string_view::npos ||
            LowerAscii(id).find(lowerQuery) != std::string::npos) {
            output.matches.push_back(CitySearchMatch{
                city.id, city.name, {}, {}, city.timezone, city.latitude, city.longitude
            });
            if (output.matches.size() >= 8) break;
        }
    }

    if (!transport || cancel.Cancelled()) return output;

    const auto encoded = UrlEncode(query);
    const std::string defaultTz = fallbackTimezone.empty() ? "Asia/Shanghai" : std::string(fallbackTimezone);
    bool networkSucceeded = false;

    // 1. Primary: Open-Meteo Geocoding API (no API key, returns IANA timezone & Chinese names).
    try {
        HttpRequest req{
            "https://geocoding-api.open-meteo.com/v1/search?name=" + encoded + "&count=8&language=zh&format=json",
            {{"Accept", "application/json"}, {"User-Agent", "Lume/1.8.4 (desktop weather)"}},
            6000u, 64 * 1024
        };
        req.direct = false;
        const auto resp = transport(req, cancel);
        if (cancel.Cancelled()) { output.error = "cancelled"; return output; }
        if (resp.status == 200 && !resp.body.empty()) {
            networkSucceeded = true;
            const auto doc = Json::parse(resp.body, nullptr, false);
            if (doc.is_object() && doc.contains("results") && doc["results"].is_array()) {
                for (const auto& item : doc["results"]) {
                    if (output.matches.size() >= 8) break;
                    if (!item.is_object() || !item.contains("latitude") || !item.contains("longitude") ||
                        !item["latitude"].is_number() || !item["longitude"].is_number()) continue;
                    const double lat = item["latitude"].get<double>();
                    const double lon = item["longitude"].get<double>();
                    const auto name = CleanField(item, "name");
                    if (name.empty()) continue;
                    const auto region = CleanField(item, "admin1");
                    const auto country = CleanField(item, "country");
                    auto tz = CleanField(item, "timezone");
                    if (tz.empty()) tz = defaultTz;
                    const auto id = CustomCityId(Location{lat, lon, name, tz});
                    if (id.empty()) continue;
                    CitySearchMatch match{id, name, region, country, tz, lat, lon};
                    if (!DuplicateMatch(output.matches, match)) output.matches.push_back(std::move(match));
                }
            }
        }
    } catch (...) {}

    // 2. Fallback: OpenStreetMap Nominatim search when Open-Meteo returned no extra matches.
    if (!cancel.Cancelled() && output.matches.size() < 4) {
        try {
            HttpRequest req{
                "https://nominatim.openstreetmap.org/search?format=jsonv2&limit=6&accept-language=zh-CN&q=" + encoded,
                {{"Accept", "application/json"}, {"User-Agent", "Lume/1.8.4 (desktop weather)"}},
                6000u, 64 * 1024
            };
            req.direct = false;
            const auto resp = transport(req, cancel);
            if (cancel.Cancelled()) { output.error = "cancelled"; return output; }
            if (resp.status == 200 && !resp.body.empty()) {
                networkSucceeded = true;
                const auto doc = Json::parse(resp.body, nullptr, false);
                if (doc.is_array()) {
                    for (const auto& item : doc) {
                        if (output.matches.size() >= 8) break;
                        if (!item.is_object()) continue;
                        const auto latStr = CleanField(item, "lat");
                        const auto lonStr = CleanField(item, "lon");
                        if (latStr.empty() || lonStr.empty()) continue;
                        double lat = 0, lon = 0;
                        try { lat = std::stod(latStr); lon = std::stod(lonStr); } catch (...) { continue; }
                        auto name = CleanField(item, "name");
                        const auto display = CleanField(item, "display_name");
                        if (name.empty() && !display.empty()) {
                            const auto comma = display.find(',');
                            name = TrimUtf8(comma == std::string::npos ? display : display.substr(0, comma));
                        }
                        if (name.empty()) continue;
                        std::string region;
                        if (!display.empty() && display != name) region = display;
                        const auto id = CustomCityId(Location{lat, lon, name, defaultTz});
                        if (id.empty()) continue;
                        CitySearchMatch match{id, name, region, {}, defaultTz, lat, lon};
                        if (!DuplicateMatch(output.matches, match)) output.matches.push_back(std::move(match));
                    }
                }
            }
        } catch (...) {}
    }

    if (output.matches.empty() && !networkSucceeded) output.error = "network";
    return output;
}

}  // namespace lume::weather
