// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/WorldDetail.h"

inline std::vector<size_t> WorldDetailSourceOffsets(
    const std::vector<CWorldDetailSource>& sources) {
    std::vector<size_t> offsets;
    offsets.reserve(sources.size() + 1);
    size_t count = 0;
    for (const auto& source : sources) {
        offsets.push_back(count);
        if (source.placements && source.meshes) count += source.placements->size();
    }
    offsets.push_back(count);
    return offsets;
}

inline bool WorldDetailPlacementBounds(const CWorldPlacement& placement,
    const CWorldMesh* mesh, CMeshBounds& bounds) {
    bounds = {};
    if (!mesh || !mesh->bounds.valid || mesh->vertices.empty() || mesh->triangles.empty()) return false;
    for (unsigned row = 0; row < 3; ++row) {
        double minimum = placement.matrix[12 + row];
        double maximum = minimum;
        for (unsigned column = 0; column < 3; ++column) {
            const double coefficient = placement.matrix[column * 4 + row];
            const double first = coefficient * mesh->bounds.minimum[column];
            const double second = coefficient * mesh->bounds.maximum[column];
            minimum += std::min(first, second);
            maximum += std::max(first, second);
        }
        if (!std::isfinite(minimum) || !std::isfinite(maximum)) return false;
        bounds.minimum[row] = minimum;
        bounds.maximum[row] = maximum;
    }
    bounds.valid = true;
    return true;
}

inline bool WorldDetailPlacementAvailable(const CWorldPlacement& placement,
    const CWorldMesh* mesh) {
    CMeshBounds bounds;
    return WorldDetailPlacementBounds(placement, mesh, bounds);
}

template<class FindMesh>
bool SelectAuthoredWorldDetails(const std::vector<CWorldDetailSource>& sources,
    const std::array<double, 3>& position, const std::vector<uint8_t>& visible,
    const FindMesh& findMesh, std::vector<uint8_t>& selected,
    double nearDistance = 300.0, double farDistance = 500.0) {
    for (const auto& source : sources)
        if (source.placements && source.meshes && !source.placements->empty() &&
            !source.authoredSectorLod) return false;

    const auto offsets = WorldDetailSourceOffsets(sources);
    selected.assign(offsets.back(), 0);
    if (!std::all_of(position.begin(), position.end(),
        [](double value) { return std::isfinite(value); })) return true;

    for (size_t sourceIndex = 0; sourceIndex < sources.size(); ++sourceIndex) {
        const auto& source = sources[sourceIndex];
        if (!source.placements || !source.meshes) continue;
        for (size_t index = 0; index < source.placements->size(); ++index) {
            const size_t target = offsets[sourceIndex] + index;
            if (!visible.empty() && (target >= visible.size() || !visible[target])) continue;
            const auto& placement = (*source.placements)[index];
            CMeshBounds bounds;
            if (!WorldDetailPlacementBounds(placement,
                findMesh(sourceIndex, placement), bounds)) continue;
            const bool nativePlacement = placement.nativeInstanceIndex != UINT32_MAX;
            const bool rangeRequired = AuthoredWorldRangeRequired(
                placement.compiledSectorVisibility, nativePlacement, placement.nativeSectorSelection);
            selected[target] = !rangeRequired ||
                AuthoredWorldPassVisible(AuthoredWorldPass(placement.passName),
                    CWorldDetailPlan::distance(bounds, position),
                    nearDistance, farDistance);
        }
    }
    return true;
}
