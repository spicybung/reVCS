// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroVolumeLight.h"
#include "Underwater.h"

struct alignas(16) Dx11ShaftConstants {
    std::array<std::array<float,16>,3> eyeToShadow{};
    std::array<float,4> splits{},direction{},color{};
};

struct alignas(16) Dx11VolumeConstants {
    using Vector=std::array<float,4>;
    std::array<float,16> inverseProjection{},eyeToWorld{};
    Vector volumeParameters{};
    std::array<Vector,CAeroLocalVolumeSelection::Maximum> positionsAndRadii{},colorsAndCutoffs{},directions{};
    Vector sceneUVScaleBias{};
    Dx11ShaftConstants shafts;
};
static_assert(sizeof(Dx11VolumeConstants)==784,"Match the volume shader constant buffer");

inline bool VcsDx11VolumeConstants(Dx11VolumeConstants& constants,
    const CAeroLocalVolumeLight* sources,unsigned count,const float* projection,const float* view,
    unsigned width,unsigned height,const std::array<float,4>& sceneUVScaleBias,
    const Dx11ShaftConstants* shafts=nullptr) {
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    if((count&&!sources)||(!count&&!shafts)||count>CAeroLocalVolumeSelection::Maximum||!projection||!view||!width||!height)
        return false;
    const float scale=std::hypot(view[0],view[1],view[2]);
    if(!std::isfinite(scale)||scale<=.0001f||
        !UnderwaterInverseViewProjection(projection,identity.data(),constants.inverseProjection)||
        !UnderwaterInverseViewProjection(view,identity.data(),constants.eyeToWorld))return false;
    constants.volumeParameters={1.0f/scale,float(count),float(width),float(height)};
    constants.sceneUVScaleBias=sceneUVScaleBias;
    constants.shafts=shafts?*shafts:Dx11ShaftConstants{};
    for(unsigned index=0;index<count;++index) {
        const auto& lamp=sources[index];
        auto& position=constants.positionsAndRadii[index];
        auto& direction=constants.directions[index];
        auto& color=constants.colorsAndCutoffs[index];
        for(unsigned axis=0;axis<3;++axis) {
            position[axis]=view[axis]*lamp.position[0]+view[4+axis]*lamp.position[1]+
                view[8+axis]*lamp.position[2]+view[12+axis];
            direction[axis]=(view[axis]*lamp.direction[0]+view[4+axis]*lamp.direction[1]+
                view[8+axis]*lamp.direction[2])/scale;
            color[axis]=lamp.color[axis];
        }
        position[3]=lamp.radius*scale;
        color[3]=lamp.packedCutoff(scale);
        direction[3]=lamp.scatteringStrength;
    }
    return true;
}
