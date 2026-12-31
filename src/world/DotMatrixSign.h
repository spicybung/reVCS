// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

struct CDotMatrixSignState {
    std::array<uint8_t, 40> columns{};
    uint32_t scroll = 0;
    uint16_t character = 0, length = 0;
    uint32_t message = 0;
    std::string dynamicText;
    float intensity = 0;
    bool active = false;
};

struct CDotMatrixBoard {
    std::array<float, 3> start, end;
    std::array<uint8_t, 3> color;
    float radius;
    int type;
};

template<class Draw>
inline void VisitDotMatrixLights(const CDotMatrixBoard& board,
    const CDotMatrixSignState& state, Draw&& draw) {
    if (!state.active || state.intensity <= 0.0f) return;
    const float stepX = (board.end[0] - board.start[0]) / 40.0f;
    const float stepY = (board.end[1] - board.start[1]) / 40.0f;
    const float stepZ = (board.end[2] - board.start[2]) / 5.0f;
    for (size_t column = 1; column < state.columns.size(); ++column) {
        const unsigned lit = state.columns[column];
        const unsigned trail = state.columns[column - 1] & ~lit;
        for (unsigned row = 0; row < 5; ++row) {
            if (((column + row * 5u) & 31u) == 0) continue;
            const unsigned bit = 1u << row;
            if (!((lit | trail) & bit)) continue;
            const bool trailing = (trail & bit) != 0;
            std::array<uint8_t, 3> color;
            for (size_t c = 0; c < color.size(); ++c) {
                const int bright = int(board.color[c] * state.intensity);
                color[c] = uint8_t(trailing ? bright / 4 : bright);
            }
            draw(std::array<float, 3>{board.start[0] + float(column) * stepX * 0.5f,
                board.start[1] + float(column) * stepY, board.start[2] + float(row) * stepZ * 0.5f},
                color, trailing ? board.radius * 0.8f : board.radius);
        }
    }
}
