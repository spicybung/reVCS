// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/textures/Texture.h"
#include <filesystem>
#include <string>
#include <vector>

enum class ePcTexturePack { Frontend, Fonts, Buttons };

struct CPcTexture {
    std::string group;
    std::string name;
    RgbaImage image;
};

bool VcsReadPcTextures(ePcTexturePack pack,
    std::vector<CPcTexture>& textures, std::string& diagnostic);
