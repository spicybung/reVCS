// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

enum class DlssMode : int {
    Off = 0,
    DLAA,
    Quality,
    Balanced,
    Performance,
    UltraPerformance
};

inline const char* DlssModeName(DlssMode mode) {
    switch (mode) {
    case DlssMode::DLAA: return "DLAA (native resolution)";
    case DlssMode::Quality: return "Quality";
    case DlssMode::Balanced: return "Balanced";
    case DlssMode::Performance: return "Performance";
    case DlssMode::UltraPerformance: return "Ultra Performance";
    default: return "Off";
    }
}

inline const char* DlssModeKey(DlssMode mode) {
    switch (mode) {
    case DlssMode::DLAA: return "dlaa";
    case DlssMode::Quality: return "quality";
    case DlssMode::Balanced: return "balanced";
    case DlssMode::Performance: return "performance";
    case DlssMode::UltraPerformance: return "ultra_performance";
    default: return "off";
    }
}

inline DlssMode DlssModeFromKey(std::string_view value) {
    if (value == "dlaa") return DlssMode::DLAA;
    if (value == "quality") return DlssMode::Quality;
    if (value == "balanced") return DlssMode::Balanced;
    if (value == "performance") return DlssMode::Performance;
    if (value == "ultra_performance") return DlssMode::UltraPerformance;
    return DlssMode::Off;
}

enum class Dx11FramePath { Direct, DirectNeural, Ultra };

inline constexpr Dx11FramePath VcsDx11FramePath(bool liveWorld,
    bool directGameplay,bool ultraProfile,bool neuralEnabled) {
    if(!liveWorld)return Dx11FramePath::Direct;
    if(ultraProfile&&!directGameplay)return Dx11FramePath::Ultra;
    return neuralEnabled?Dx11FramePath::DirectNeural:Dx11FramePath::Direct;
}

struct CNeuralRenderingSettings {
    bool enabled=false;
    float intensity=.5f;
    float tone=.5f;
    float structure=.5f;
    unsigned style=0;
    unsigned passes=1;
};

inline constexpr unsigned MaxNeuralPasses=4;

inline constexpr CNeuralRenderingSettings RealisticPreset() {
    CNeuralRenderingSettings settings{};
    settings.enabled=true;
    settings.intensity=1.f;
    settings.tone=1.f;
    settings.structure=1.f;
    settings.passes=MaxNeuralPasses;
    return settings;
}

inline constexpr unsigned NeuralPassCount(unsigned value) {
    return value<1u?1u:value>MaxNeuralPasses?MaxNeuralPasses:value;
}
inline constexpr const char* NeuralPassName(unsigned value) {
    if(value==4u)return "4 passes (experimental)";
    return value==2u?"2 passes":value==3u?"3 passes (experimental)":"1 pass";
}
