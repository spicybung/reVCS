// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VehicleEnvironment.h"
#include "src/core/Sky.h"

namespace VcsWeaponFinishDraw {

struct Vertex {
    float x, y, z, nx, ny, nz, mask;
};
struct Light {
    std::array<std::array<float,3>,3> eyeToWorld;
    std::array<float,3> horizon, zenith, ground, sun, lightDirection;
    float alpha;
    unsigned environment;
    int mapMode, faceSize;
};

inline Light lighting(const CSkyState& sky,const float* cameraView,uint8_t alpha,
    unsigned nativeMap,const CVehicleEnvironmentState* scene) {
    Light light{};
    light.eyeToWorld=EnvironmentEyeToWorld(cameraView);
    light.horizon={sky.horizon.r,sky.horizon.g,sky.horizon.b};
    light.zenith={sky.zenith.r,sky.zenith.g,sky.zenith.b};
    light.ground={sky.objectAmbient.r*.48f,sky.objectAmbient.g*.48f,sky.objectAmbient.b*.48f};
    const bool moon=sky.sunDirectionZ<=0.f;
    const auto& source=moon?sky.moon:sky.sunCore;
    const float brightness=(moon?.24f:1.f)*(1.f-.8f*std::clamp(sky.rainIntensity,0.f,1.f));
    light.sun={source.r*brightness,source.g*brightness,source.b*brightness};
    light.lightDirection=moon?std::array<float,3>{sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ}:
        std::array<float,3>{sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
    light.alpha=float(alpha)/255.f;
    if(nativeMap) {
        light.mapMode=1;light.environment=nativeMap;
    } else if(scene&&scene->enabled&&scene->ready&&scene->texture) {
        light.mapMode=2;light.environment=scene->texture;light.faceSize=scene->faceSize;
    }
    return light;
}

}
