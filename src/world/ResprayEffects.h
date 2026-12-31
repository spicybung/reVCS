// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/MissionGarage.h"
#include "src/audio/ResprayDoor.h"

inline void VcsResprayFrontend(CScriptWorld& world, uint16_t event) {
    if (world.audioSubsystemEnabled && world.frontendAudioEnabled && world.scriptSounds.size() < 4096)
        world.scriptSounds.push_back({event, {world.x,world.y,world.z}, true});
}

inline void VcsResprayDoorSound(CScriptWorld& world,
    const CScriptWorld::Garage& garage, uint16_t event) {
    if (!world.audioSubsystemEnabled || world.scriptSounds.size() >= 4096) return;
    CResprayDoorSource source;
    if (!source.bind(world, garage)) return;
    CScriptWorld::ScriptSound sound{event,source.position(garage)};
    sound.resprayGarageDoor = true;
    world.scriptSounds.push_back(sound);
}

inline void VcsResprayPaintEffects(CScriptWorld& world,
    const CScriptWorld::Garage& garage, const CScriptWorld::VehicleScriptState& car) {
    std::array<uint8_t,3> rgb{};
    if (!world.createScriptParticles || !world.vehiclePaintRgb ||
        !world.vehiclePaintRgb(car.model, car.primaryColor, rgb)) return;
    const auto box = VcsMissionGarageBounds(garage.bounds);
    const float centerX = (box[0]+box[1])*0.5f, centerY = (box[2]+box[3])*0.5f;
    using Point = std::array<float,2>;
    const std::array<Point,4> corners{{{box[0],box[2]}, {box[0],box[3]}, {box[1],box[2]}, {box[1],box[3]}}};
    const std::array<Point,4> sides{{{centerX,box[2]}, {box[0],centerY}, {centerX,box[3]}, {box[1],centerY}}};
    const auto camera = world.particleCameraPosition ? world.particleCameraPosition() :
        std::array<float,3>{world.x,world.y,world.z};
    const auto nearest = [&](const Point& a, const Point& b) {
        const float ax=a[0]-camera[0], ay=a[1]-camera[1], bx=b[0]-camera[0], by=b[1]-camera[1];
        return ax*ax+ay*ay < bx*bx+by*by;
    };
    const Point side = *std::min_element(sides.begin(), sides.end(), nearest);
    const Point corner = *std::min_element(corners.begin(), corners.end(), nearest);
    const float nx = side[0]-centerX, ny = side[1]-centerY;
    const float length = std::hypot(nx,ny);
    if (length <= 0) return;
    const Point normal{nx/length,ny/length};
    const float halfWidth=std::hypot(corner[0]-side[0],corner[1]-side[1]);
    const float floor=garage.bounds[2];
    std::vector<CScriptWorld::ScriptParticle> request(1);
    auto& particle=request.front();
    particle.type=24;
    particle.color={rgb[0],rgb[1],rgb[2],150};
    particle.velocity={normal[0]*0.04f,normal[1]*0.04f,0};
    const auto random = [&]() {return float(world.nextNativeRandom())/2147483648.0f;};
    std::string detail;
    // # PSP 333B20 and PS2 41F718 interleave the three placement draws with AddParticle's own RNG.
    for (unsigned i=0;i<200;++i) {
        const float along=-halfWidth+2.0f*halfWidth*random();
        const float depth=-0.5f+0.4f-6.4f*random();
        particle.position={side[0]+along*normal[1]+depth*normal[0],
            side[1]-along*normal[0]+depth*normal[1],floor-0.4f+0.4f*random()};
        if (!world.createScriptParticles(request,detail)) break;
    }
}
