// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "MotorcycleDoor.h"
#include "src/peds/AnimationRoot.h"
#include "VehicleRoom.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

constexpr uint32_t VcsJetSkiAnimationGroup=3;

inline bool ReadVcsJetSkiEntryRoots(const std::vector<uint8_t>& bytes,
    std::array<std::array<float,3>,2>& result) {
    std::array<std::array<float,3>,2> roots{};
    if(!ReadVcsAnimationRoot(bytes,VcsJetSkiAnimationGroup,194,roots[0])||
        !ReadVcsAnimationRoot(bytes,VcsJetSkiAnimationGroup,208,roots[1]))return false;
    result=roots;
    return true;
}

inline uint32_t VcsJetSkiAssociation(std::string_view action,bool right,
    bool passenger,bool strongWaterContact,bool highAlign) {
    if(action=="align")return (right?85u:65u)+(highAlign?1u:0u);
    if(action=="enter")return right?209u:208u;
    if(action=="exit")return strongWaterContact?(right?213u:212u):(right?199u:198u);
    if(action=="sit")return passenger?204u:187u;
    return UINT32_MAX;
}

inline bool VcsJetSkiDoorPosition(const std::array<float,16>& frame,
    const std::array<float,3>& root,const std::array<float,3>& seat,
    const std::array<float,3>& collisionMaximum,bool rightHandSide,
    std::array<float,3>& result) {
    return MotorcycleDoorPosition(frame,root,seat,collisionMaximum,rightHandSide,result);
}

inline bool VcsJetSkiHighAlign(float doorEntityZ,float pedestrianEntityZ) {
    return std::isfinite(doorEntityZ)&&std::isfinite(pedestrianEntityZ)&&
        doorEntityZ-pedestrianEntityZ>4.4f;
}

using JetSkiRoomQuery=CVcsVehicleRoomQuery;

inline bool VcsJetSkiSeekReached(float x,float y,float doorX,float doorY) {
    const float dx=doorX-x,dy=doorY-y;
    return std::isfinite(dx)&&std::isfinite(dy)&&std::sqrt(dx*dx+dy*dy)<.5f;
}

inline bool VcsJetSkiRoomSupport(float ceiling,float ground) {
    return VcsVehicleRoomSupport(ceiling,ground);
}

inline bool VcsJetSkiRoomQuery(const std::array<float,16>& frame,
    const std::array<float,3>& seat,const std::array<float,3>& door,bool rightHandSide,
    JetSkiRoomQuery& result) {
    return VcsVehicleRoomQuery(frame,seat,door,rightHandSide,result);
}
