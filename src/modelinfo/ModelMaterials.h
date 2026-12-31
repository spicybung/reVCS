// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "ModelInfo.h"

inline std::string MaterialTextureName(const CModelFile& model, size_t materialIndex) {
    const auto& names = model.previewMaterialTextureNames();
    if (materialIndex >= names.size()) return {};
    return names[materialIndex];
}
