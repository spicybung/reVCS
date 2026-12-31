// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct CGeometryAoPlacementKey {
    const void* vertices=nullptr;
    const void* triangles=nullptr;
    size_t vertexCount=0;
    size_t triangleCount=0;
    uint32_t id=UINT32_MAX;
    std::array<float,16> transform{};
    bool operator==(const CGeometryAoPlacementKey& other) const {
        return vertices==other.vertices && triangles==other.triangles &&
            vertexCount==other.vertexCount && triangleCount==other.triangleCount &&
            id==other.id && transform==other.transform;
    }
};

inline CGeometryAoPlacementKey GeometryAoPlacementKey(
    const CWorldMesh& mesh,const float* transform,uint32_t id) {
    CGeometryAoPlacementKey result;
    result.vertices=mesh.vertices.data();result.triangles=mesh.triangles.data();
    result.vertexCount=mesh.vertices.size();result.triangleCount=mesh.triangles.size();result.id=id;
    if(transform)std::copy_n(transform,16,result.transform.begin());
    return result;
}

struct CGeometryAoTextureKey {
    const void* pixels=nullptr;
    size_t count=0;
    int width=0;
    int height=0;
    uint32_t flags=0;
    bool operator==(const CGeometryAoTextureKey& other) const {
        return pixels==other.pixels && count==other.count && width==other.width &&
            height==other.height && flags==other.flags;
    }
};
inline CGeometryAoTextureKey GeometryAoTextureKey(
    const CDirectTextureResource& texture) {
    return {texture.rgba.data(),texture.rgba.size(),texture.width,texture.height,
        (uint32_t(texture.formatFlags)<<16)|texture.rasterFlags};
}
