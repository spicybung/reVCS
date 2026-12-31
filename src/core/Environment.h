// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>

inline constexpr float NativePhysicsRate = 50.0f;
inline constexpr float NativeGravity = 0.008f;
inline constexpr float GravityPerSecond =
    NativeGravity * NativePhysicsRate * NativePhysicsRate;

inline const char* NativeWeatherName(unsigned index, bool vcs) {
    static const char* common[] = {"Sunny", "Cloudy", "Rainy", "Foggy", "Extra sunny",
        "Hurricane", "Extra colours"};
    return index < 7 ? common[index] : ("Ultra sunny");
}
inline float WeatherWind(unsigned weather) {
    constexpr std::array<float,8> strength{{0.25f,0.7f,1.0f,0.0f,0.0f,2.0f,0.0f,0.0f}};
    return strength[std::min(weather,7u)];
}

inline std::array<float,3> WeatherWindVector(unsigned previous,unsigned current,
    float interpolation,float directionDegrees) {
    if(!std::isfinite(interpolation))interpolation=0.0f;
    if(!std::isfinite(directionDegrees))directionDegrees=45.0f;
    const float blend=std::clamp(interpolation,0.0f,1.0f);
    const float first=WeatherWind(previous);
    const float strength=first+(WeatherWind(current)-first)*blend;
    const float angle=directionDegrees*.01745329251994329577f;
    return {std::cos(angle)*strength,std::sin(angle)*strength,0.0f};
}
