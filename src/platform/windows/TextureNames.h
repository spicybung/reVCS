// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static std::string normalizeMaterialTextureName(std::string name) {
    name = asciiLower(name);
    size_t separator = name.find_last_of("/\\");
    if (separator != std::string::npos) name.erase(0, separator + 1u);
    size_t extension = name.find_last_of('.');
    if (extension != std::string::npos) {
        std::string suffix = name.substr(extension);
        if (suffix == ".png" || suffix == ".bmp" || suffix == ".tga" || suffix == ".dds" ||
            suffix == ".jpg" || suffix == ".jpeg" || suffix == ".xtx" || suffix == ".chk" || suffix == ".txd")
            name.resize(extension);
    }
    return name;
}

#include "src/renderer/WeaponReflection.h"
