// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <vector>
struct CAeroClusterLight;

struct CAeroLocalVolumeLight;
struct CAeroMaterialLights;
namespace VcsDx11 {
#ifdef REVCS_ENABLE_DIRECTX
bool active();
void disableClusterLights();
void setClusterLights(const std::vector<CAeroClusterLight>& lights,
    const float* view,const float* projection);
void setAeroMaterialLights(const CAeroMaterialLights& frame);
void drawAeroVolumes(const CAeroLocalVolumeLight* lights,unsigned count,const float* projection,const float* view,
    const std::array<float,3>& shafts={});
#else
inline bool active(){return false;}
inline void disableClusterLights(){}
inline void setClusterLights(const std::vector<CAeroClusterLight>&,const float*,const float*){}
inline void setAeroMaterialLights(const CAeroMaterialLights&){}
inline void drawAeroVolumes(const CAeroLocalVolumeLight*,unsigned,const float*,const float*,
    const std::array<float,3>& ={}){}
#endif
}
