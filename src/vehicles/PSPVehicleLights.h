// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/renderer/C2dLights.h"
#include "VehicleLights.h"

template<class Actors>
inline void RegisterPspVehiclePointLights(std::vector<CC2dPointLight>& output,
    const CGame& runtime,const Actors& actors,const std::array<float,3>& camera,
    float trafficDensity=1,int occupiedVehicle=-1,float clockSeconds=0.0f) {
    CPs2PointLights nearby;
    RegisterVehiclePointLights(nearby,runtime,actors,camera,trafficDensity,occupiedVehicle,clockSeconds);
    for(size_t index=0;index<nearby.count;++index) {
        const auto& source=nearby.lights[index];
        CC2dPointLight light;
        light.position={source.position[0],source.position[1],source.position[2]};
        light.color=source.color;
        light.radius=source.radius;
        light.emergencySiren=source.emergencySiren;
        light.direction=source.direction;
        light.directional=source.type==1;
        output.push_back(light);
    }
}
