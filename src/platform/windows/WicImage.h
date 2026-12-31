// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/textures/Texture.h"
#include <string>

bool loadImageWithWic(const std::wstring& path, RgbaImage& image, std::string& errorMessage);
bool savePngWithWic(const std::wstring& path, const RgbaImage& image, std::string& errorMessage);
