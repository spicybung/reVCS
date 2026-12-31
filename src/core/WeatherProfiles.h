// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Environment.h"

enum class eWeatherProfile : unsigned {
    VcsPs2, VcsPsp
};

inline constexpr unsigned WeatherProfileCount = 2;

inline constexpr bool NativeWeatherProfile(eWeatherProfile profile) {
    return unsigned(profile) < WeatherProfileCount;
}
inline constexpr eWeatherProfile WeatherProfile(bool, bool psp) {
    return psp ? eWeatherProfile::VcsPsp : eWeatherProfile::VcsPs2;
}
inline constexpr bool WeatherProfilePsp(eWeatherProfile profile) {
    return profile == eWeatherProfile::VcsPsp;
}
inline const char* WeatherProfileName(eWeatherProfile profile) {
    if(!NativeWeatherProfile(profile)) return "Unknown";
    return WeatherProfilePsp(profile) ? "VCS PSP" : "VCS PS2";
}
inline constexpr unsigned VcsWeatherCount(eWeatherProfile profile) {
    return NativeWeatherProfile(profile) ? 8u : 0u;
}
inline const char* WeatherName(eWeatherProfile profile, unsigned weather) {
    if(weather >= VcsWeatherCount(profile)) return "Unknown";
    return NativeWeatherName(weather, true);
}
inline constexpr bool WeatherProfileAvailable(eWeatherProfile profile,
    bool playing, eWeatherProfile game) {
    return NativeWeatherProfile(profile) && (!playing || profile == game);
}
inline constexpr float NativeWeatherRain(unsigned weather) {
    return weather == 2u || weather == 5u ? 1.0f : 0.0f;
}
