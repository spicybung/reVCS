// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cmath>
#include <limits>
#include <string>

enum class eShadowSubject : unsigned { Character, Vehicle, Motorcycle, HeldWeapon, Count };
enum class eWeaponHolder { None, LocalPlayer, Other };

struct CActorShadowPasses {
    using Counts=std::array<unsigned,static_cast<unsigned>(eShadowSubject::Count)>;
    Counts nearActors{},distantActors{},drawn{};

    bool allows(eShadowSubject subject,bool priority,float distanceSquared,unsigned budget) const {
        if(!std::isfinite(distanceSquared)||distanceSquared<0||distanceSquared>50.f*50.f)return false;
        if(priority)return true;
        const unsigned index=static_cast<unsigned>(subject);
        if(distanceSquared<=15.f*15.f)
            return nearActors[index]<(budget>=4?3u:budget>=2?2u:1u);
        return budget>=2&&distantActors[index]<(budget>=4?2u:1u);
    }

    void record(eShadowSubject subject,bool priority,float distanceSquared) {
        const unsigned index=static_cast<unsigned>(subject);
        ++drawn[index];
        if(!priority)++(distanceSquared<=15.f*15.f?nearActors:distantActors)[index];
    }

    std::string summary() const {
        return std::to_string(drawn[0])+" characters, "+std::to_string(drawn[1])+" vehicles, "+
            std::to_string(drawn[2])+" motorcycles, "+std::to_string(drawn[3])+" held weapons";
    }
};

inline float ActorDistanceSquared(const float* camera,const float* modelView,
    const std::array<float,3>& center) {
    const float scaleSquared=camera[0]*camera[0]+camera[1]*camera[1]+camera[2]*camera[2];
    if(!std::isfinite(scaleSquared)||scaleSquared<=1.e-12f)return std::numeric_limits<float>::infinity();
    float sum=0;
    for(unsigned axis=0;axis<3;++axis) {
        const float component=modelView[axis]*center[0]+modelView[axis+4]*center[1]+
            modelView[axis+8]*center[2]+modelView[axis+12];
        sum+=component*component;
    }
    return sum/scaleSquared;
}
