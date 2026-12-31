// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Archive.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

// # BEACH and MAINLA use different IDs for the same water surfaces. # Identify unnamed rasters from their decoded pixels.
inline bool DecorativeWaterTexture(const CDirectTextureResource& texture,
    std::string_view shortName = {}) {
    if (texture.width <= 0 || texture.height <= 0 ||
        texture.rgba.size() != uint64_t(texture.width) * texture.height * 4u)
        return false;
    // # Native scenery dictionaries retain the basename, including on PS2.
    std::string_view name = texture.name;
    if (!name.empty() && name.substr(0, 7) != "texture") {
        name = name.substr(0, name.find_last_of('.'));
        if (name == "waterclear256" || name == "waterclear256a" || name == "golfwater" ||
            name == "poolwater" || name == "waterpool" || name == "fakewater")
            return true;
    }
    if (shortName == "rclear256a" || shortName == "aterclear256" || shortName == "olfwater")
        return true;

    if (texture.width != texture.height) return false;
    uint32_t expected;
    if (texture.width == 64) {
        switch (texture.rgba.front()) {
        case 49:  expected = 0x4bc1e4d6u; break; // BEACH 1319, MAINLA 1831
        case 27:  expected = 0xa39f6976u; break; // BEACH 2209, MAINLA 2134
        case 38:  expected = 0xc9db66c8u; break; // BEACH 2618, MAINLA 2230
        case 250: expected = 0x7f746a54u; break; // BEACH 2322
        default: return false;
        }
    } else if (texture.width == 16) {
        switch (texture.rgba.front()) {
        case 24: expected = 0x6fd8b141u; break; // BEACH 4263, MAINLA 4324
        case 8:  expected = 0x3aa8208du; break; // BEACH 4184, MAINLA 4257
        default: return false;
        }
    } else {
        return false;
    }
    uint32_t hash = 2166136261u;
    for (const uint8_t value : texture.rgba)
        hash = (hash ^ value) * 16777619u;
    return hash == expected;
}

inline bool DecorativeWaterTriangle(const CWorldMesh& mesh,
    uint32_t a, uint32_t b, uint32_t c, const float* matrix) {
    const auto& vertices = mesh.vertices;
    if (!matrix || a >= vertices.size() || b >= vertices.size() || c >= vertices.size() ||
        !std::isfinite(matrix[12]) || !std::isfinite(matrix[13]) || !std::isfinite(matrix[14]))
        return false;

    const auto& origin = vertices[a];
    const auto edge = [&](const CWorldMeshVertex& vertex) {
        const float x = vertex.x - origin.x;
        const float y = vertex.y - origin.y;
        const float z = vertex.z - origin.z;
        return std::array<float, 3>{
            matrix[0] * x + matrix[4] * y + matrix[8]  * z,
            matrix[1] * x + matrix[5] * y + matrix[9]  * z,
            matrix[2] * x + matrix[6] * y + matrix[10] * z
        };
    };
    const auto u = edge(vertices[b]);
    const auto v = edge(vertices[c]);
    const float nx = u[1] * v[2] - u[2] * v[1];
    const float ny = u[2] * v[0] - u[0] * v[2];
    const float nz = u[0] * v[1] - u[1] * v[0];
    constexpr float maxSlope = 0.05f;
    return std::isfinite(nz) && std::abs(nz) > 1.0e-5f &&
        nx * nx + ny * ny <= maxSlope * maxSlope * nz * nz;
}

template<class Iterator>
const CDirectTextureResource* ResolveWorldTexture(
    Iterator first, Iterator last,
    const CWorldMesh& mesh,
    const CWorldPlacement& placement
) {
    if (first == last) return nullptr;

    // # A resource ID is meaningful within its owner table, not across all IMG chunks. Prefer the exact allocation owner of the mesh when available.
    if (mesh.textureScopeOffset != uint64_t(-1)) {
        for (auto candidate = first; candidate != last; ++candidate) {
            const auto* texture = *candidate;
            if (texture != nullptr &&
                texture->storedInImg == mesh.textureScopeInImg &&
                uint64_t(texture->baseOffset) == mesh.textureScopeOffset) {
                return texture;
            }
        }
    }

    // # Sector-local resources take priority over resources with the same ID from other streamed sectors.
    if (mesh.sectorIndex != 0xFFFFFFFFu) {
        for (auto candidate = first; candidate != last; ++candidate) {
            const auto* texture = *candidate;
            if (texture != nullptr && texture->storedInImg &&
                texture->scopeSectorIndex == mesh.sectorIndex) {
                return texture;
            }
        }
    }

    // # AREA resources are only shared within their actual streaming cell.
    const int32_t cellX = mesh.hasTextureScopeCell ?
        mesh.textureScopeCellX : int32_t(placement.sectorX / 3u);
    const int32_t cellY = mesh.hasTextureScopeCell ?
        mesh.textureScopeCellY : int32_t(placement.sectorY / 3u);
    if (mesh.hasTextureScopeCell || mesh.sectorIndex != 0xFFFFFFFFu) {
        for (auto candidate = first; candidate != last; ++candidate) {
            const auto* texture = *candidate;
            if (texture != nullptr && texture->hasScopeCell &&
                texture->scopeCellX == cellX && texture->scopeCellY == cellY) {
                return texture;
            }
        }
    }

    // # Master LVZ resources are valid fallbacks for streamed meshes, but only when a unique master binding exists. Do not use unrelated sector IDs.
    const CDirectTextureResource* master = nullptr;
    for (auto candidate = first; candidate != last; ++candidate) {
        const auto* texture = *candidate;
        if (texture == nullptr || texture->storedInImg ||
            texture->hasScopeCell || texture->scopeSectorIndex != 0xFFFFFFFFu ||
            texture->baseOffset != 0u) continue;
        if (master != nullptr && (master->rgba != texture->rgba ||
            master->width != texture->width || master->height != texture->height)) {
            master = nullptr;
            break;
        }
        master = texture;
    }
    if (master != nullptr) return master;

    // # Copies are interchangeable only when their decoded pixels are identical.
    const auto* firstCandidate = *first;
    if (firstCandidate != nullptr && firstCandidate->unambiguousMaterialBinding) {
        return firstCandidate;
    }

    // # Never bind a local ID from an unrelated container simply because it is the sole candidate carrying that number.
    auto second = first;
    ++second;
    if (second == last && firstCandidate != nullptr &&
        !firstCandidate->storedInImg && !firstCandidate->hasScopeCell &&
        firstCandidate->scopeSectorIndex == 0xFFFFFFFFu) {
        return firstCandidate;
    }
    return nullptr;
}

inline const CDirectTextureResource* ResolveWorldTexture(
    const std::vector<const CDirectTextureResource*>& candidates,
    const CWorldMesh& mesh,
    const CWorldPlacement& placement
) {
    return ResolveWorldTexture(candidates.begin(), candidates.end(), mesh, placement);
}
