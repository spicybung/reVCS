// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "PlayerPed.h"
#include "ServiceRoles.h"
#include <algorithm>

inline bool LoadServicePedestrians(const CDtzArchive& archive,
    std::vector<CGameModel>& assets,std::string* error=nullptr) {
    static const char* names[]{"cop","swat","fbi","army","medic","fireman",
        "vice1","vice2","dea1","dea2","bcop","Gang4A","Gang4B"};
    for(const char* name:names) {
        uint32_t model=0;
        if(!archive.findModelIdByName(name,model))continue;
        if(std::any_of(assets.begin(),assets.end(),[&](const auto& asset) {
            return asset.pedStats.valid&&asset.pedStats.modelId==model;
        }))continue;
        std::vector<CGameModel> loaded;std::string diagnostic;
        if(!revcsLoadModels(archive,{name},loaded,diagnostic)) {
            if(diagnostic.find("PS2 DMA/VIF/VU/FIFO [")!=std::string::npos) {
                if(error)*error=diagnostic;
                return false;
            }
            continue;
        }
        for(auto& asset:loaded)
            if(asset.pedStats.valid&&asset.pedStats.modelId==model)
                assets.push_back(std::move(asset));
    }
    return true;
}
