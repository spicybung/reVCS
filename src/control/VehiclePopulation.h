// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/NativeRandom.h"
#include "src/peds/Population.h"
#include "src/peds/ServicePopulation.h"
#include "src/vehicles/VCSBonusCars.h"

struct CPopulationVehicleChoice {
    size_t model=SIZE_MAX;
    int nativeClass=-1;
};

inline size_t ResidentPopulationVehicle(const CGame& runtime,uint32_t model) {
    if(VcsBonusCar(model))return SIZE_MAX;
    for(size_t index=0;index<runtime.modelDefinitions.size();++index)
        if(runtime.modelDefinitions[index].modelId==model)return index;
    return SIZE_MAX;
}

inline size_t ChooseVcsVehicleByClass(const CGame& runtime,
    const std::vector<size_t>& models,int vehicleClass,uint32_t& random) {
    const auto weight=[&](size_t model)->uint16_t {
        if(model>=runtime.modelDefinitions.size())return 0;
        const auto& definition=runtime.modelDefinitions[model];
        // # TOPFUN has no civilian traffic class in VCS.
        if(definition.modelId==242||definition.vehicleClass!=vehicleClass||
            VcsBonusCar(definition.modelId))return 0;
        return definition.frequency;
    };
    uint64_t total=0;
    for(size_t model:models)total+=weight(model);
    if(!total||total>UINT32_MAX)return SIZE_MAX;
    const uint32_t selected=NativeRandomRange(random,uint32_t(total));
    uint64_t cumulative=0;
    for(size_t model:models) {
        const auto frequency=weight(model);
        if(!frequency)continue;
        cumulative+=frequency;
        // # 432AD0 selects the first cumulative frequency >= decision.
        if(selected<=cumulative)return model;
    }
    return SIZE_MAX;
}

inline bool ResidentPopulationPedestrian(const CGame& runtime,int32_t model) {
    return model>0&&std::any_of(runtime.pedestrianModelStats.begin(),runtime.pedestrianModelStats.end(),
        [model](const auto& stats){return stats.valid&&stats.modelId==uint32_t(model);});
}

inline uint32_t VcsPopulationPoliceModel(const CGame& runtime,uint32_t& random,
    bool canCreateViceCrew=false) {
    const auto resident=[&](uint32_t model) {
        return ResidentPopulationVehicle(runtime,model)!=SIZE_MAX;
    };
    const auto pedestrian=[&](int32_t model) {
        return ResidentPopulationPedestrian(runtime,model);
    };
    if(canCreateViceCrew&&runtime.missionEnvironment&&
        VcsViceDispatchEligible(runtime.missionEnvironment->vcsViceDispatch,runtime.wanted,
            runtime.missionEnvironment->gameMilliseconds,resident(204),pedestrian(117),pedestrian(118)))
        return 204;
    if(runtime.wanted==4&&resident(234)&&pedestrian(9))
        return NativeRandomRange(random,3)==2?234:207;
    if(runtime.wanted==5&&resident(193)&&pedestrian(10))return 193;
    if(runtime.wanted>=6&&resident(246)&&resident(218)&&pedestrian(11))
        return NativeRandomRange(random,2)?246:218;
    if(runtime.wanted<2&&resident(191)&&pedestrian(119))
        return NativeRandomRange(random,3)==2?191:207;
    return 207;
}

inline CPopulationVehicleChoice ChooseVcsPopulationVehicle(
    const CGame& runtime,const CPopulation& population,bool boat,
    uint32_t& random,const CWorld* world=nullptr,bool canCreateViceCrew=false) {
    const auto& models=boat?runtime.waterModels:runtime.roadModels;
    if(!population.available||!runtime.missionEnvironment)return {};
    const int kind=boat?-1:PopulationKind(population,true,VcsNativeRandom(random));
    for(unsigned attempt=0;attempt<10;++attempt) {
        CPopulationVehicleChoice choice;
        if(kind==9) {
            const uint32_t model=VcsPopulationPoliceModel(runtime,random,canCreateViceCrew);
            choice.model=ResidentPopulationVehicle(runtime,model);
            choice.nativeClass=model==191?24:13;
        } else if(kind>=0) {
            const auto& gang=runtime.missionEnvironment->gangs[size_t(kind)];
            if(!ResidentPopulationPedestrian(runtime,gang.pedModels[0])||
                !ResidentPopulationPedestrian(runtime,gang.pedModels[1]))continue;
            if(gang.carModel>0)choice.model=ResidentPopulationVehicle(runtime,uint32_t(gang.carModel));
            choice.nativeClass=14+kind;
        } else {
            choice.nativeClass=VcsPopulationClass(population,boat,VcsNativeRandom(random));
            if(choice.nativeClass<0)return {};
            choice.model=ChooseVcsVehicleByClass(runtime,models,choice.nativeClass,random);
        }
        if(choice.model==SIZE_MAX||std::find(models.begin(),models.end(),choice.model)==models.end())continue;
        if(world) {
            const auto collision=world->collisionModels.find(runtime.modelDefinitions[choice.model].modelId);
            if(collision!=world->collisionModels.end()&&collision->second.boundingRadius>20)return {};
        }
        return choice;
    }
    return {};
}
