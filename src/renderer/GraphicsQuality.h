// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

struct CGraphicsQualitySettings {
    bool fxaa=false;
    bool anisotropic16x=false;
};

inline float RequestedAnisotropy(const CGraphicsQualitySettings& settings,
    bool targetProfile,float maximum) {
    if(!targetProfile||!settings.anisotropic16x)return 1.0f;
    if(!std::isfinite(maximum)||maximum<1.0f)return 1.0f;
    return std::min(16.0f,maximum);
}
