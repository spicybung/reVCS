// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/ModelInfo.h"

#include <cstdint>
#include <array>
#include <vector>

enum class eGlSurfaceMode {
    Textured,
    Solid,
    Wireframe
};

class CGraphicsSynthesizer {
public:
    void BeginFrame(int width, int height) const;
    void ResetSurfaceState() const;
    void ConfigureWorldFog(bool enabled,const std::array<float,3>& color,float start,float end) const;
    void DrawGrid(float extent, float step) const;
    void DrawBounds(
        float minX, float minY, float minZ,
        float maxX, float maxY, float maxZ) const;
    void DrawSimpleSurface(
        const std::vector<CModelPoint>& points,
        const std::vector<CModelTriangle>& triangles,
        const std::vector<CModelTexcoord>& texcoords,
        eGlSurfaceMode mode,
        unsigned int textureId,
        bool flipV) const;
};
