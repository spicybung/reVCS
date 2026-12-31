// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/control/RunningScript.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

inline size_t AmbientPedestrianModelLimit(bool vcs,int populationKind) {
    return populationKind==9||(populationKind==3)?SIZE_MAX:2;
}

inline std::vector<uint32_t> PresentPedestrianModels(
    const CGame& runtime,size_t actorCount,size_t replacedSlot=SIZE_MAX) {
    std::vector<uint32_t> models;
    models.reserve(actorCount);
    for(size_t index=0;index<actorCount&&index<runtime.pedestrians.size();++index) {
        const auto& ped=runtime.pedestrians[index];
        if(index==replacedSlot||ped.renderAlpha==0||!ped.stats.valid)continue;
        if(ped.scriptHandle>=0&&runtime.missionEnvironment&&
            runtime.missionEnvironment->missionCharacters.count(ped.scriptHandle))continue;
        models.push_back(ped.stats.modelId);
    }
    if(runtime.missionEnvironment) {
        for(const auto& entry:runtime.missionEnvironment->missionCharacters) {
            const auto& character=entry.second;
            if(character.model>=0&&character.visible&&!character.removeFromWorld&&character.vehicle<0)
                models.push_back(uint32_t(character.model));
        }
    }
    return models;
}

inline std::vector<size_t> ResidentPedestrianOccurrences(
    const std::vector<CPedStats>& resident,const std::vector<uint32_t>& present) {
    std::vector<size_t> result;
    for(uint32_t model:present) {
        for(size_t index=0;index<resident.size();++index)
            if(resident[index].valid&&resident[index].modelId==model)result.push_back(index);
    }
    return result;
}
