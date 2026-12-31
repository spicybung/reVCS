// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>

struct CWorldMesh;
struct CWorldPlacement;
struct CDirectTextureResource;

enum class eGrassRaster { None, Candidate, Pure, Blend };
struct CGrassSlot {
    const CDirectTextureResource* texture = nullptr;
    bool blend = false;
};

eGrassRaster GrassRaster(const CDirectTextureResource& texture);
eGrassRaster GrassRaster(const CDirectTextureResource& texture,eGrassRaster authored);
eGrassRaster NamedGrass(const std::string& name);
std::shared_ptr<const CWorldMesh> TessellateGrass(
    const CWorldMesh& mesh,const CWorldPlacement& placement,
    const std::map<uint32_t,CGrassSlot>& slots,size_t extraTriangleLimit=1536);
