// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <string>
#include <vector>

struct CWorldMesh;
struct CWorldMeshVertex;

bool TrunkMaterial(const std::string& model,const std::string& material);
std::shared_ptr<const CWorldMesh> RoundTrunk(const CWorldMesh& source);
std::shared_ptr<const CWorldMesh> RoundTrunkMaterials(const CWorldMesh& source,
    const std::vector<unsigned>& materialIds);
void FitTrunkBinding(const CWorldMesh& source,const CWorldMesh& rounded,
    std::vector<CWorldMeshVertex>& binding);
