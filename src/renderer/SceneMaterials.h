// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"
#include <algorithm>
#include <vector>

template<class Visit>
bool VisitSceneMaterialRuns(const CWorldMesh& mesh,const Visit& visit) {
    uint32_t previous=0;
    bool havePrevious=false;
    for(const auto& triangle:mesh.triangles) {
        if(havePrevious&&triangle.textureId==previous)continue;
        previous=triangle.textureId;
        havePrevious=true;
        if(!visit(triangle.textureId))return false;
    }
    return true;
}

inline void CollectSceneMaterials(const CWorldMesh& mesh,
    std::vector<uint32_t>& materials) {
    materials.clear();
    VisitSceneMaterialRuns(mesh,[&](uint32_t material) {
        const auto position=std::lower_bound(materials.begin(),materials.end(),material);
        if(position==materials.end()||*position!=material)
            materials.insert(position,material);
        return true;
    });
}
