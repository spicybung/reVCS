// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"

inline bool DotMatrixVisible(const CScriptWorld& world) {
    return std::any_of(world.dotMatrixSigns.begin(), world.dotMatrixSigns.end(),
        [](const auto& sign) { return sign.active && sign.intensity > 0.0f; });
}

template<class Texture>
inline void VcsDrawDotMatrixSigns(const CScriptWorld& world, bool vcs,
    const float* view, Texture&& coronaTexture) {
    if (!DotMatrixVisible(world)) return;
    const GLuint texture = coronaTexture();
    if (!texture) return;
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < world.dotMatrixSigns.size(); ++i) {
        VisitDotMatrixLights(MissionDotMatrixBoard(vcs, i), world.dotMatrixSigns[i],
            [&](const auto& center, const auto& color, float radius) {
                glColor4f(color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, 1.0f);
                for (const auto& corner : std::array<std::array<int, 2>, 4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                    const float x = radius * corner[0];
                    const float y = radius * corner[1];
                    glTexCoord2f((corner[0] + 1) * 0.5f, (1 - corner[1]) * 0.5f);
                    glVertex3f(center[0] + view[0] * x + view[1] * y,
                        center[1] + view[4] * x + view[5] * y, center[2] + view[8] * x + view[9] * y);
                }
            });
    }
    glEnd();
}
