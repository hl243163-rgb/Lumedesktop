#pragma once
#include "core/weather/weather.h"
#include "core/weather/weather_provider.h"
#include <string>
#include <string_view>
#include <vector>

namespace lume::weather {

struct CitySearchMatch {
    std::string id;
    std::string name;
    std::string region;
    std::string country;
    std::string timezone;
    double latitude = 0;
    double longitude = 0;
};

struct CitySearchResult {
    std::vector<CitySearchMatch> matches;
    std::string error;
};

CitySearchResult SearchWeatherCities(const HttpTransport& transport,
                                     std::string_view query,
                                     const Cancellation& cancel,
                                     std::string_view fallbackTimezone = "Asia/Shanghai");

}  // namespace lume::weather
