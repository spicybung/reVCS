// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/renderer/PS2Lighting.h"

#include <algorithm>
#include <array>
#include <cmath>

inline bool MakeMuzzleEmission(float remaining,float lifetime,
    const std::array<float,3>& position,CPs2PointLight& light) {
    if(!std::isfinite(remaining)||!std::isfinite(lifetime)||remaining<=0.0f||lifetime<=0.0f)
        return false;
    for(float component:position)if(!std::isfinite(component))return false;
    const float fade=std::clamp(remaining/lifetime,0.0f,1.0f);
    light={};
    light.position=position;
    light.radius=2.0f;
    light.color={.30f*fade,.16f*fade,.045f*fade};
    light.muzzleFlash=true;
    return true;
}
