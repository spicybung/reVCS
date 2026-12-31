// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DtzArchive.h"

struct CDtzArtworkHeaders {
    uint32_t menu;
    uint32_t fontSize;
    uint32_t fonts;
};

inline CDtzArtworkHeaders DtzArtworkHeaders(const CDtzArchive& archive) {
    if (archive.gameVariant() == eDtzGameVariant::Vcs) return {0xE0, 0xF8, 0xFC};
    if (archive.isPsp()) return {0xD8, 0xDC, 0xE0};
    return {0xD4, 0xD8, 0xDC};
}
