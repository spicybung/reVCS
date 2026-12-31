// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/ModelInfo.h"
#include <memory>
// # Render-only Loop refinement. Original geometry, edits and collision stay intact.
struct CSubdivWeight { uint32_t source; float weight; };
struct CSubdivMesh {
    std::vector<std::vector<CSubdivWeight>> stencils;
    // # UV seams can split output vertices but still share a smooth normal.
    std::vector<uint32_t> normalGroups;
    size_t sourceCount=0;
    std::vector<CModelPoint> points;
    std::vector<CModelTriangle> triangles;
    std::vector<CModelTexcoord> uv;
    std::vector<CModelPrelight> colours;
};
inline bool SubdivisionPreservesVehicleDetails(bool vehicleMaterial, bool sharedWheelComponent) {
    return vehicleMaterial && !sharedWheelComponent;
}
// # Loop refinement can move rigid mesh corners and open seams between separate world or vehicle parts. Restrict it to character geometry.
inline bool ShouldSubdivideActor(bool vehicleMaterial, bool characterMaterial) {
    return characterMaterial && !vehicleMaterial;
}
std::shared_ptr<const CSubdivMesh> AeroSubdivide(
    const std::vector<CModelPoint>& points,
    const std::vector<CModelTriangle>& triangles,
    const std::vector<CModelTexcoord>& uv,
    const std::vector<CModelPrelight>& colours,
    bool preserveVehicleDetails = false,
    const std::vector<CModelSkinWeights>* skinWeights = nullptr);
void VcsClearSubdivisionCache();

// # Evaluate cached subdivision on the already skinned control mesh. No per-frame topology rebuild.
bool PoseSubdivision(const CSubdivMesh& mesh,
    const std::vector<CModelPoint>& posed,std::vector<CModelPoint>& output);

// # Poll render-thread results; only one bounded world refinement runs at a time.
std::shared_ptr<const CSubdivMesh> AeroSubdivideWorld(
    std::vector<CModelPoint> points,
    std::vector<CModelTriangle> triangles,
    std::vector<CModelTexcoord> uv,
    std::vector<CModelPrelight> colours);
