// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/PedStats.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class eServiceRole : uint8_t {
    Civilian, Police, Swat, Fbi, Army, Paramedic, Firefighter, MotorcyclePolice, Vice, Dea
};

inline std::string ServiceModelStem(std::string name) {
    const auto slash=name.find_last_of("/\\");
    if(slash!=std::string::npos)name.erase(0,slash+1);
    const auto dot=name.find_last_of('.');
    if(dot!=std::string::npos)name.resize(dot);
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
    return name;
}

inline bool LawEnforcementRole(eServiceRole role) {
    return role==eServiceRole::Police||role==eServiceRole::Swat||
        role==eServiceRole::Fbi||role==eServiceRole::Army||
        role==eServiceRole::MotorcyclePolice||role==eServiceRole::Vice||role==eServiceRole::Dea;
}

inline bool EmergencySirenRole(eServiceRole role) {
    return (LawEnforcementRole(role)&&role!=eServiceRole::Army)||
        role==eServiceRole::Paramedic||role==eServiceRole::Firefighter;
}

inline eServiceRole NativeVehicleSirenRole(uint32_t model,bool vcs) {
    {
        switch(model) {
        case 191:return eServiceRole::MotorcyclePolice;
        case 193:return eServiceRole::Fbi;
        case 194:return eServiceRole::Firefighter;
        case 207:return eServiceRole::Police;
        case 227:return eServiceRole::Paramedic;
        case 234:return eServiceRole::Swat;
        default:return eServiceRole::Civilian;
        }
    }
}

inline eServiceRole ServicePedestrianRole(const std::string& model,[[maybe_unused]] bool vcs) {
    const auto name=ServiceModelStem(model);
    if(name=="cop"||name=="cop2"||name=="cop3"||name=="cop4")return eServiceRole::Police;
    if(name=="bcop")return eServiceRole::MotorcyclePolice;
    if(name=="vice1"||name=="vice2")return eServiceRole::Vice;
    if(name=="dea1"||name=="dea2")return eServiceRole::Dea;
    if(name=="swat")return eServiceRole::Swat;
    if(name=="fbi")return eServiceRole::Fbi;
    if(name=="army"||name=="soldier")return eServiceRole::Army;
    if(name=="medic"||name=="paramedic")return eServiceRole::Paramedic;
    if(name=="fireman"||name=="firefighter")return eServiceRole::Firefighter;
    return eServiceRole::Civilian;
}

inline eServiceRole ServicePedestrianRole(const std::string& model,bool vcs,
    const CPedStats& stats) {
    const auto namedRole=ServicePedestrianRole(model,vcs);
    if((namedRole!=eServiceRole::Civilian)||!stats.valid)return namedRole;
    if(stats.pedType==16)return eServiceRole::Paramedic;
    if(stats.pedType==17)return eServiceRole::Firefighter;
    return eServiceRole::Civilian;
}

inline eServiceRole ServiceVehicleRole(const std::string& model) {
    const auto name=ServiceModelStem(model);
    if(name=="police"||name=="policem"||name=="polmav"||name=="predator"||name=="polcar")return eServiceRole::Police;
    if(name=="electrap"||name=="polbike"||name=="policeb")return eServiceRole::MotorcyclePolice;
    if(name=="enforcer"||name=="enforce")return eServiceRole::Swat;
    if(name=="fbicar"||name=="fbi"||name=="fbiranch"||name=="fbiwash"||name=="fbiran")return eServiceRole::Fbi;
    if(name=="barracks"||name=="barrackb"||name=="rhino"||name=="hunter")return eServiceRole::Army;
    if(name=="ambulan"||name=="ambulance")return eServiceRole::Paramedic;
    if(name=="firetruk"||name=="firetruck")return eServiceRole::Firefighter;
    return eServiceRole::Civilian;
}

inline bool CivilianPedestrianModelAllowed(
    const std::vector<std::array<uint32_t,16>>& groups,uint32_t model) {
    if(groups.empty())return true;
    for(const auto& group:groups)
        if(std::find(group.begin(),group.end(),model)!=group.end())return true;
    return false;
}

inline size_t ChooseVehicleDriver(eServiceRole vehicleRole,int vehicleClass,
    const std::vector<CPedStats>& models,const std::vector<eServiceRole>& roles,uint32_t variation,
    const std::vector<std::array<uint32_t,16>>* groups=nullptr) {
    std::vector<size_t> candidates;
    for(size_t index=0;index<models.size()&&index<roles.size();++index) {
        if(roles[index]!=vehicleRole||!models[index].valid||models[index].pedType==0)continue;
        if(vehicleRole==eServiceRole::Civilian&&models[index].pedType!=4&&models[index].pedType!=5)continue;
        if(vehicleRole==eServiceRole::Civilian&&groups&&
            !CivilianPedestrianModelAllowed(*groups,models[index].modelId))continue;
        if(vehicleRole==eServiceRole::Civilian&&models[index].vehicleClassMask&&
            vehicleClass>=0&&vehicleClass<32&&!(models[index].vehicleClassMask&(uint32_t(1)<<vehicleClass)))continue;
        candidates.push_back(index);
    }
    return candidates.empty()?SIZE_MAX:candidates[variation%candidates.size()];
}
