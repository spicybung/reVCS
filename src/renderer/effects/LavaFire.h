// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/control/RunningScript.h"
#include "src/core/Game.h"

#include <algorithm>
#include <cmath>

enum class eLavaFireTarget : uint8_t {
    None=0,Player,Pedestrian,Vehicle,MissionCharacter,Object
};

inline void SetWaterIsLava(CGame& runtime,bool enabled) {
    runtime.waterIsLava=enabled;
    if(!enabled)runtime.effects.erase(std::remove_if(runtime.effects.begin(),runtime.effects.end(),
        [](const auto& effect){return effect.lavaTargetKind!=0;}),runtime.effects.end());
}

inline bool TouchesLava(const CWorld& world,
    const CVector& position,float bottomOffset=0) {
    float height=0;
    return std::isfinite(position.z)&&std::isfinite(bottomOffset)&&
        NativeWaterHeight(world,position.x,position.y,height)&&
        position.z+bottomOffset<=height+.05f;
}

inline void UpdateLavaFire(CGame& runtime,
    const CWorld& world,const std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>* vehicles,const CVector& player) {
    auto& effects=runtime.effects;
    if(!runtime.waterIsLava||!world.waterEnabled) {
        effects.erase(std::remove_if(effects.begin(),effects.end(),
            [](const auto& effect){return effect.lavaTargetKind!=0;}),effects.end());
        return;
    }
    const auto positionFor=[&](eLavaFireTarget kind,int32_t index,uint64_t identity,
        CVector& position,float& bottom) {
        bottom=0;
        if(kind==eLavaFireTarget::Player) {
            if(runtime.health<=0||runtime.riderFireproof())return false;
            position=player;return true;
        }
        if(kind==eLavaFireTarget::Pedestrian) {
            if(index<0||size_t(index)>=pedestrians.size()||size_t(index)>=runtime.pedestrians.size())return false;
            const auto& ped=runtime.pedestrians[size_t(index)];
            if(ped.health<=0||!ped.renderAlpha||ped.speechIdentity!=identity)return false;
            if(ped.scriptHandle>=0&&runtime.missionEnvironment&&
                runtime.missionEnvironment->missionCharacters.count(ped.scriptHandle))return false;
            position=pedestrians[size_t(index)].position;return true;
        }
        if(kind==eLavaFireTarget::Vehicle) {
            if(!vehicles||index<0||size_t(index)>=vehicles->size()||size_t(index)>=runtime.vehicles.size())return false;
            const auto& vehicle=runtime.vehicles[size_t(index)];
            if(vehicle.health<=0||!vehicle.visible||!vehicle.canBeDamaged||vehicle.scriptHandle!=int32_t(identity))return false;
            position=(*vehicles)[size_t(index)].position;
            bottom=std::min(0.0f,vehicle.nativeDefinition.previewMinimumZ);return true;
        }
        if(!runtime.missionEnvironment)return false;
        if(kind==eLavaFireTarget::MissionCharacter) {
            const auto found=runtime.missionEnvironment->missionCharacters.find(index);
            if(found==runtime.missionEnvironment->missionCharacters.end()||!found->second.alive||
                found->second.health<=0||!found->second.visible||found->second.model!=int32_t(identity))return false;
            position={found->second.x,found->second.y,found->second.z};return true;
        }
        if(kind==eLavaFireTarget::Object) {
            const auto& objects=runtime.missionEnvironment->objects;
            const auto found=std::find_if(objects.begin(),objects.end(),[&](const auto& object){return object.handle==index;});
            if(found==objects.end()||!found->damage.visible||found->model!=int32_t(identity))return false;
            position={found->x,found->y,found->z};
            const auto model=world.collisionModels.find(uint32_t(found->model));
            if(model!=world.collisionModels.end())bottom=std::min(0.0f,model->second.minimum.z);
            return true;
        }
        return false;
    };
    for(auto& effect:effects)if(effect.lavaTargetKind) {
        CVector position;float bottom=0;
        const auto kind=eLavaFireTarget(effect.lavaTargetKind);
        if(!positionFor(kind,effect.lavaTarget,effect.lavaIdentity,position,bottom)) {
            effect.remaining=0;continue;
        }
        effect.position=position;
        if(TouchesLava(world,position,bottom))effect.remaining=3.0f;
    }
    const auto ignite=[&](eLavaFireTarget kind,int32_t index,uint64_t identity) {
        CVector position;float bottom=0;
        if(!positionFor(kind,index,identity,position,bottom)||!TouchesLava(world,position,bottom))return;
        const auto existing=std::find_if(effects.begin(),effects.end(),[&](const auto& effect) {
            return effect.lavaTargetKind==uint8_t(kind)&&effect.lavaTarget==index&&
                effect.lavaIdentity==identity&&effect.remaining>0;
        });
        if(existing!=effects.end()||effects.size()>=256)return;
        CEffect effect;
        effect.kind=eParticleKind::Flame;effect.position=position;
        effect.remaining=3.0f;effect.radius=.42f;effect.damage=20.0f;
        effect.nativeWeapon=17;
        effect.owner=INT32_MAX;effect.lavaTargetKind=uint8_t(kind);
        effect.lavaTarget=index;effect.lavaIdentity=identity;
        effects.push_back(effect);
    };
    ignite(eLavaFireTarget::Player,0,0);
    for(size_t index=0;index<pedestrians.size()&&index<runtime.pedestrians.size();++index)
        ignite(eLavaFireTarget::Pedestrian,int32_t(index),runtime.pedestrians[index].speechIdentity);
    if(vehicles)for(size_t index=0;index<vehicles->size()&&index<runtime.vehicles.size();++index)
        ignite(eLavaFireTarget::Vehicle,int32_t(index),uint64_t(int64_t(runtime.vehicles[index].scriptHandle)));
    if(runtime.missionEnvironment) {
        for(const auto& entry:runtime.missionEnvironment->missionCharacters)
            if(entry.first!=(0))
                ignite(eLavaFireTarget::MissionCharacter,entry.first,uint64_t(int64_t(entry.second.model)));
        for(const auto& object:runtime.missionEnvironment->objects)
            ignite(eLavaFireTarget::Object,object.handle,uint64_t(int64_t(object.model)));
    }
}
