// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct CRadarTileBounds {
    float west, north, east, south;
    float firstUV, lastUV;
};

inline CRadarTileBounds VcsRadarTileBounds(int index, int grid, float tileSize, float minimum) {
    const float west = minimum + (index % grid) * tileSize;
    const float north = minimum + (grid - index / grid) * tileSize;
    if (grid != 8)
        return {west, north, west + tileSize, north - tileSize, 0.0f, 1.0f};

    // # SLUS_215.90 0x117448 and 0x114C98. Move the map, leave Vic and the blips alone.
    constexpr float scale = 127.0f / 128.0f;
    constexpr float x = 1.5f, y = 5.0f;
    // # 0x114E68 draws from the middle of the first pixel to the middle of the last.
    constexpr float edge = 0.5f / 128.0f;
    return {west * scale + x, north * scale + y,
            (west + tileSize) * scale + x, (north - tileSize) * scale + y,
            edge, 1.0f - edge};
}
