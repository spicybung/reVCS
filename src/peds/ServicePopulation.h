// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"

inline eServiceRole VehicleServiceRole(const CGame& runtime,
    const CVehicle& vehicle) {
    if(vehicle.vcsViceUnit&&vehicle.nativeDefinition.modelId==204)
        return eServiceRole::Vice;
    return vehicle.model<runtime.modelServiceRoles.size()?runtime.modelServiceRoles[vehicle.model]:vehicle.serviceRole;
}

inline int32_t VcsLawVehicleDriverModel(uint32_t nativeModel) {
    switch (nativeModel) {
    case 191: return 119;
    case 193: return 10;
    case 207: return 8;
    case 218: case 246: return 11;
    case 234: return 9;
    default: return -1;
    }
}

inline size_t VehicleDriverModel(const CGame& runtime,
    const CVehicle& vehicle,uint32_t variation=0) {
    const auto role=VehicleServiceRole(runtime,vehicle);
    const auto& models=runtime.pedestrianModelStats;
    const auto& roles=runtime.pedestrianModelRoles;
    if(vehicle.vcsViceUnit&&vehicle.nativeDefinition.modelId==204&&
        vehicle.vcsViceCrewSequence<4) {
        const uint32_t nativeModel=VcsViceCrewModel(vehicle.vcsViceCrewSequence);
        for(size_t index=0;index<models.size()&&index<roles.size();++index)
            if(models[index].valid&&models[index].pedType==6&&models[index].modelId==nativeModel&&
                roles[index]==eServiceRole::Vice)return index;
        return SIZE_MAX;
    }
    if((vehicle.scriptHandle<0)&&
        (vehicle.nativeDefinition.vehicleClass==13||vehicle.nativeDefinition.vehicleClass==24)) {
        const int32_t nativeModel=VcsLawVehicleDriverModel(vehicle.nativeDefinition.modelId);
        if(nativeModel>=0)for(size_t index=0;index<models.size()&&index<roles.size();++index)
            if(models[index].valid&&models[index].pedType==6&&models[index].modelId==uint32_t(nativeModel))return index;
    }
    const int gang=vehicle.nativeDefinition.vehicleClass-14;
    if(role==eServiceRole::Civilian&&gang>=0&&gang<9&&runtime.missionEnvironment) {
        const auto& gangModels=runtime.missionEnvironment->gangs[size_t(gang)].pedModels;
        const auto matches=[&](size_t model) {
            return model<models.size()&&models[model].valid&&
                (int32_t(models[model].modelId)==gangModels[0]||int32_t(models[model].modelId)==gangModels[1]);
        };
        if(matches(vehicle.driverModel))return vehicle.driverModel;
        for(unsigned candidate=0;candidate<2;++candidate) {
            const int32_t nativeModel=gangModels[(variation+candidate)%2];
            for(size_t index=0;index<models.size();++index)
                if(nativeModel>0&&int32_t(models[index].modelId)==nativeModel&&matches(index))return index;
        }
        return SIZE_MAX;
    }
    if(vehicle.driverModel<models.size()&&vehicle.driverModel<roles.size()&&
        roles[vehicle.driverModel]==role&&models[vehicle.driverModel].valid&&
        (role!=eServiceRole::Civilian||
            ((models[vehicle.driverModel].pedType==4||models[vehicle.driverModel].pedType==5)&&
             CivilianPedestrianModelAllowed(runtime.pedestrianGroups,models[vehicle.driverModel].modelId))))
        return vehicle.driverModel;
    return ChooseVehicleDriver(role,vehicle.nativeDefinition.vehicleClass,models,roles,variation,
        &runtime.pedestrianGroups);
}

inline bool AssignVehicleDriver(const CGame& runtime,
    CVehicle& vehicle,uint32_t variation) {
    vehicle.serviceRole=VehicleServiceRole(runtime,vehicle);
    vehicle.driverModel=VehicleDriverModel(runtime,vehicle,variation);
    return vehicle.driverModel!=SIZE_MAX;
}
