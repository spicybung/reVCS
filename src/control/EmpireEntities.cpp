// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmpireEntities.h"
#include "RunningScript.h"
#include "src/streaming/World.h"
#include "ScriptObject.h"

#include <cmath>
#include <set>
#include <utility>
#include <vector>

// # Native animated-building slots
bool ValidAnimatedEmpireEntities(const CScriptWorld& world) {
    if(world.animatedEmpireFreeCursor< -1||world.animatedEmpireFreeCursor>=int32_t(world.animatedEmpireEntities.size()))return false;
    std::set<std::pair<int32_t,bool>> occupied;
    for(const auto& entity:world.animatedEmpireEntities) {
        if(entity.site<0) {
            if(entity.site!=-1||entity.model!=-1||entity.construction||entity.detailed)return false;
            continue;
        }
        if(size_t(entity.site)>=world.empireSites.size()||entity.model<0||
            (entity.construction&&entity.detailed)||!occupied.emplace(entity.site,entity.construction).second)return false;
    }
    return true;
}


int32_t AllocateAnimatedEmpireEntity(CScriptWorld& world) {
    // # Native 288198 creates 20 slots. 473CE0 increments before examining a slot and wraps once; allocation is independent of the empire site ID.
    for(size_t attempt=0;attempt<world.animatedEmpireEntities.size();++attempt) {
        world.animatedEmpireFreeCursor=(world.animatedEmpireFreeCursor+1)%int32_t(world.animatedEmpireEntities.size());
        if(world.animatedEmpireEntities[size_t(world.animatedEmpireFreeCursor)].site<0)
            return world.animatedEmpireFreeCursor;
    }
    return -1;
}

void ReleaseAnimatedEmpireEntity(CScriptWorld& world,size_t slot) {
    if(slot>=world.animatedEmpireEntities.size())return;
    world.animatedEmpireEntities[slot]={};
    if(int32_t(slot)<world.animatedEmpireFreeCursor)world.animatedEmpireFreeCursor=int32_t(slot);
}

std::array<float,16> AnimatedEmpireMatrix(int32_t site) {
    if(site<0||size_t(site)>=VcsEmpireSites.size())return {};
    const auto& pose=VcsEmpireSites[size_t(site)];
    return ScriptObjectMatrix(pose[0],pose[1],pose[2],0,0,pose[3]*57.2957763671875f);
}

// # Streaming and detail changes
void UpdateAnimatedEmpireEntities(CScriptWorld& world,float cameraX,float cameraY) {
    if(!world.modelIdByName||!std::isfinite(cameraX)||!std::isfinite(cameraY))return;
    world.empireRequestedModels.clear();
    constexpr size_t siteCount = VcsEmpireSites.size();
    static_assert(std::tuple_size_v<decltype(world.empireSites)> == siteCount);
    std::array<CEmpireVisual,siteCount> visuals;
    std::array<std::array<int32_t,2>,siteCount> wantedModels;
    std::vector<std::string> names;
    std::vector<std::pair<size_t,size_t>> destinations;
    for(size_t site=0;site<world.empireSites.size();++site) {
        const auto& state=world.empireSites[site];
        auto& visual=visuals[site];
        visual=EmpireVisual(state.type,state.scale,state.state,state.damaged,
            VcsEmpireSites[site],cameraX,cameraY);
        wantedModels[site].fill(-1);
        const std::array<std::string,2> parts{visual.building,
            !visual.building.empty()&&visual.construction?"eb_cons_a":""};
        for(size_t part=0;part<parts.size();++part)if(!parts[part].empty()) {
            names.push_back(parts[part]);
            destinations.emplace_back(site,part);
        }
    }
    std::vector<int32_t> resolved;
    if(world.modelIdsByNames&&!names.empty())resolved=world.modelIdsByNames(names);
    if(resolved.size()!=names.size()) {
        resolved.clear();
        for(const auto& name:names)resolved.push_back(world.modelIdByName(name));
    }
    for(size_t index=0;index<resolved.size();++index)
        wantedModels[destinations[index].first][destinations[index].second]=resolved[index];
    std::array<std::array<bool,2>,siteCount> present{};
    for(const auto& parts:wantedModels)
        for(int32_t model:parts)if(model>=0)world.empireRequestedModels.insert(model);

    // # Free obsolete slots before allocating anything. A camera cut can replace the entire pool.
    for(size_t slot=0;slot<world.animatedEmpireEntities.size();++slot) {
        auto& entity=world.animatedEmpireEntities[slot];
        if(entity.site<0)continue;
        const size_t site=size_t(entity.site);
        if(site>=wantedModels.size()) {ReleaseAnimatedEmpireEntity(world,slot);continue;}
        const size_t part=entity.construction?1:0;
        const int32_t wanted=wantedModels[site][part];
        if(wanted>=0&&wanted==entity.model&&!present[site][part]) {
            present[site][part]=true;
            entity.detailed=!part&&visuals[site].detailed;
            continue;
        }
        // # Native 2E4F38 retains the old LOD while the replacement streams.
        if(!part&&!entity.detailed&&wanted>=0&&!world.residentModels.count(wanted)&&!present[site][0]) {
            world.empireRequestedModels.insert(entity.model);
            present[site][0]=true;
            continue;
        }
        ReleaseAnimatedEmpireEntity(world,slot);
    }
    for(size_t slot=0;slot<world.animatedEmpireEntities.size();++slot) {
        const auto& entity=world.animatedEmpireEntities[slot];
        if(entity.site>=0&&entity.construction&&!present[size_t(entity.site)][0]) {
            present[size_t(entity.site)][1]=false;
            ReleaseAnimatedEmpireEntity(world,slot);
        }
    }
    // # Building handles take priority over the separate construction overlay.
    for(size_t part=0;part<2;++part) {
        for(size_t site=0;site<wantedModels.size();++site) {
            const int32_t wanted=wantedModels[site][part];
            if(present[site][part]||wanted<0||!world.residentModels.count(wanted))continue;
            if(part&&!present[site][0])continue;
            const int32_t slot=AllocateAnimatedEmpireEntity(world);
            if(slot<0)return;
            auto& entity=world.animatedEmpireEntities[size_t(slot)];
            entity.site=int32_t(site);entity.model=wanted;entity.construction=part==1;
            entity.detailed=part==0&&visuals[site].detailed;
            present[site][part]=true;
        }
    }
}

// # MAIN.SCM building references
int32_t GetEmpireBuildingHandle(const CScriptWorld& world,int32_t site,
    float cameraX,float cameraY) {
    if(site<0||size_t(site)>=world.empireSites.size()||!world.modelIdByName)return -1;
    const auto& state=world.empireSites[size_t(site)];
    const auto visual=EmpireVisual(state.type,state.scale,state.state,state.damaged,
        VcsEmpireSites[size_t(site)],cameraX,cameraY);
    const int32_t expected=visual.building.empty()?-1:world.modelIdByName(visual.building);
    if(expected<0)return -1;
    for(size_t slot=0;slot<world.animatedEmpireEntities.size();++slot) {
        const auto& entity=world.animatedEmpireEntities[slot];
        if(entity.site==site&&!entity.construction&&entity.model==expected)
            return int32_t(0x800000u|uint32_t(slot));
    }
    return -1;
}

bool ResolveScriptEntityModelMatrix(const CScriptWorld& world,
    const CWorld& native,int32_t handle,int32_t& model,std::array<float,16>& matrix) {
    const uint32_t bits=uint32_t(handle);
    if(bits&0x1000000u) {
        const uint32_t slot=bits&0x7FFFFFu;
        for(const auto& instance:native.instances)if(instance.poolHeader==0x24&&instance.poolIndex==slot) {
            model=int32_t(instance.modelId);matrix=instance.matrix;return true;
        }
        return false;
    }
    if(bits&0x800000u) {
        const uint32_t slot=bits&0x7FFFFFu;
        if(slot>=world.animatedEmpireEntities.size())return false;
        const auto& entity=world.animatedEmpireEntities[slot];
        if(entity.site<0||entity.model<0)return false;
        model=entity.model;matrix=AnimatedEmpireMatrix(entity.site);return true;
    }
    if(handle<0)return false;
    for(const auto& object:world.objects)if(object.handle==handle) {
        model=object.model;
        matrix=ScriptObjectMatrix(object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading);
        return true;
    }
    const int32_t slot=handle>>8;
    for(const auto& object:world.objects)if(object.nativePoolIndex==slot) {
        model=object.model;
        matrix=ScriptObjectMatrix(object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading);
        return true;
    }
    return false;
}
