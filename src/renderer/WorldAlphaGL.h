// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "WorldAlpha.h"

inline void BindWorldAlphaPass(int consoleProfile, unsigned phase, unsigned pass) {
    const auto state = WorldAlphaPass(consoleProfile, phase, pass);
    const GLenum comparison = state.comparison == eWorldAlphaComparison::Less ? GL_LESS :
        state.comparison == eWorldAlphaComparison::Greater ? GL_GREATER : GL_GEQUAL;
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(comparison, state.reference);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, state.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(state.writeDepth ? GL_TRUE : GL_FALSE);
}
