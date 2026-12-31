// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "FlowDeformation.h"
#include "src/weapons/WeaponTypes.h"
#include <vector>

inline bool ParticleUsesWindField(const CParticle& particle) {
    switch(particle.kind) {
    case eParticleKind::Smoke:
    case eParticleKind::Exhaust:
    case eParticleKind::EngineSmoke:
    case eParticleKind::Gas:
    case eParticleKind::Steam:
    case eParticleKind::Leaves:
    case eParticleKind::WheelDirt:
    case eParticleKind::FootDust:
        return true;
    case eParticleKind::Water:
        return !particle.waterSurface&&!particle.swimmingParticle;
    default:return false;
    }
}

inline CFlow3 ParticleWindOffset(const CParticle& particle,
    float seconds,const CVector& wind) {
    CFlow3 offset;
    if(!ParticleUsesWindField(particle)||!std::isfinite(seconds))return offset;
    const float age=std::clamp(particle.lifetime-particle.remaining,0.0f,4.0f);
    const float step=age*.25f;
    const float coupling=particle.kind==eParticleKind::Water?.10f:.32f;
    const CFlow3 birth{particle.position.x-particle.velocity.x*age,
        particle.position.y-particle.velocity.y*age,particle.position.z-particle.velocity.z*age};
    for(unsigned index=0;index<4;++index) {
        const float elapsed=(float(index)+.5f)*step;
        const auto flow=VcsCurlNoise((birth.x+particle.velocity.x*elapsed+offset.x)*.28f,
            (birth.y+particle.velocity.y*elapsed+offset.y)*.28f,
            (birth.z+particle.velocity.z*elapsed+offset.z)*.28f,seconds-age+elapsed);
        offset.x+=(wind.x*.18f+flow.x*coupling)*step;
        offset.y+=(wind.y*.18f+flow.y*coupling)*step;
        offset.z+=(wind.z*.10f+flow.z*coupling*.35f)*step;
    }
    return offset;
}

inline float ParticleSoftDistance(const CParticle& particle) {
    if(particle.waterSurface||particle.kind==eParticleKind::BloodPool)return 0.0f;
    if(ParticleUsesWindField(particle)||particle.kind==eParticleKind::Flame||
       particle.kind==eParticleKind::Explosion)
        return std::clamp(particle.size*.65f,.10f,1.8f);
    return 0.0f;
}

struct CParticleFlowInput {
    std::array<float,4> positionAge{};
    std::array<float,4> velocityCoupling{};
};
static_assert(sizeof(CParticleFlowInput)==32);

inline std::vector<CParticleFlowInput> ParticleFlowInputs(
    const std::vector<CParticle>& particles) {
    std::vector<CParticleFlowInput> result(particles.size());
    for(size_t index=0;index<particles.size();++index) {
        const auto& particle=particles[index];
        if(!ParticleUsesWindField(particle))continue;
        const float age=std::clamp(particle.lifetime-particle.remaining,0.0f,4.0f);
        if(!std::isfinite(age)||!std::isfinite(particle.position.x)||!std::isfinite(particle.position.y)||
            !std::isfinite(particle.position.z)||!std::isfinite(particle.velocity.x)||
            !std::isfinite(particle.velocity.y)||!std::isfinite(particle.velocity.z))continue;
        result[index].positionAge={particle.position.x,particle.position.y,particle.position.z,age};
        result[index].velocityCoupling={particle.velocity.x,particle.velocity.y,particle.velocity.z,
            particle.kind==eParticleKind::Water?.10f:.32f};
    }
    return result;
}
