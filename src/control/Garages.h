// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "RunningScript.h"
#include "src/streaming/World.h"
#include "src/world/ResprayBounds.h"
#include <algorithm>
#include <cmath>
#include <set>

inline bool PrepareGarageDoors(const std::vector<uint8_t>& data,const CWorld& native,
    const CScriptWorld::Garage& garage,CScriptWorld::GarageDoorState& state,
    std::string& error) {
    if(data.size()<0x60||native.instances.empty()) {
        error="Garage doors require the native model-index table and placements.";return false;
    }
    const auto word=[&](size_t offset) {
        return uint32_t(data[offset])|uint32_t(data[offset+1])<<8|
            uint32_t(data[offset+2])<<16|uint32_t(data[offset+3])<<24;
    };
    const uint32_t table=word(0x5C),modelCount=word(0x38);
    if(!table||uint64_t(table)+282u*2u>data.size()) {
        error="Truncated native garage-door model table.";return false;
    }
    std::set<uint32_t> doorModels;
    const auto add=[&](size_t index) {
        const size_t at=size_t(table)+index*2;
        const int32_t model=int16_t(uint16_t(data[at])|uint16_t(data[at+1])<<8);
        if(model>=0&&uint32_t(model)<modelCount)doorModels.insert(uint32_t(model));
    };
    // # CModelIndices preserves the retail garage-door members consecutively; GARAGEDOOR8 is absent. Door2_sjl is the separate final garage door.
    for(size_t index=63;index<=100;++index)add(index);
    add(281);
    if(doorModels.empty()) {error="No native garage-door model identities were decoded.";return false;}
    const auto& b=garage.bounds;
    const float centerX=(b[3]+b[5])*.5f,centerY=(b[4]+b[6])*.5f;
    const CNativeCollisionInstance* first=nullptr,*second=nullptr;
    for(const auto& instance:native.instances) {
        if(instance.poolHeader!=0x2C||!doorModels.count(instance.modelId)||
            std::fabs(instance.matrix[12]-centerX)>=20||std::fabs(instance.matrix[13]-centerY)>=20)continue;
        if(!first)first=&instance;else second=&instance;
    }
    if(first&&second) {
        const float ax=first->matrix[12]-centerX,ay=first->matrix[13]-centerY;
        const float bx=second->matrix[12]-centerX,by=second->matrix[13]-centerY;
        if(ax*bx+ay*by>0) {
            if(ax*ax+ay*ay>=bx*bx+by*by)first=second;
            second=nullptr;
        }
    }
    CScriptWorld::GarageDoorState decoded;
    if(first) {
        const auto collision=native.collisionModels.find(first->modelId);
        if(collision==native.collisionModels.end()) {error="Native garage-door collision bounds are unavailable.";return false;}
        decoded.height=collision->second.maximum.z-collision->second.minimum.z-.1f;
        if(!std::isfinite(decoded.height)||decoded.height<=0) {error="Native garage-door height is invalid.";return false;}
    }
    if(garage.swingDoor)decoded.height=std::max(0.01f,decoded.height*.5f-.1f);
    for(const auto* door:{first,second})if(door) {
        const uint64_t key=uint64_t(door->poolHeader)<<32|door->poolIndex;
        const auto original=native.originalScriptInstanceMatrices.find(key);
        decoded.doors.push_back({key,door->modelId,original==native.originalScriptInstanceMatrices.end()?door->matrix:original->second});
    }
    if(!garage.locked&&((garage.type>=2&&garage.type<=5)||garage.type==12)) {
        decoded.state=1;decoded.position=decoded.height;
    }
    state=std::move(decoded);return true;
}

inline std::array<float,16> GarageDoorMatrix(const CScriptWorld::GarageDoor& door,
    const CScriptWorld::GarageDoorState& state,bool swing) {
    auto matrix=door.originalMatrix;
    matrix[14]+=state.position;
    if(swing) {
        matrix[12]+=state.position*matrix[5]*(5.0f/6.0f);
        matrix[13]-=state.position*matrix[4]*(5.0f/6.0f);
        const float angle=-(state.position/state.height)*1.5707963267948966f;
        const std::array<float,3> up{-std::sin(angle)*matrix[5],std::sin(angle)*matrix[4],std::cos(angle)};
        matrix[0]=up[1]*matrix[6]-up[2]*matrix[5];
        matrix[1]=up[2]*matrix[4]-up[0]*matrix[6];
        matrix[2]=up[0]*matrix[5]-up[1]*matrix[4];
        matrix[8]=up[0];matrix[9]=up[1];matrix[10]=up[2];
    }
    return matrix;
}

inline bool ApplyGarageDoors(CScriptWorld& world,
    const CScriptWorld::Garage& garage,const CScriptWorld::GarageDoorState& state,
    std::string& error) {
    if(!world.applyGarageDoorTransform) {error="Garage doors require a native collision and render transform binding.";return false;}
    for(const auto& door:state.doors) {
        const auto matrix=
            GarageDoorMatrix(door,state,garage.swingDoor);
        if(!world.applyGarageDoorTransform(door,matrix,error))return false;
    }
    return true;
}

