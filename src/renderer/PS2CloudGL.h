// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "CompatShaderGL.h"
#include "PS2CloudShader.h"

inline bool Ps2BeginCloudProgram(uint32_t& resource, int& previousProgram) {
    const auto functions = CompatGlFunctions();
    if (!functions.valid()) return false;
    if (!resource) {
        resource=LinkCompatProgram(functions,VcsPs2CloudVertexShader,
            VcsPs2CloudFragmentShader);
        if(!resource)return false;
    }
    glGetIntegerv(0x8B8D, &previousProgram);
    functions.useProgram(resource);
    functions.uniformInteger(functions.getUniform(resource, "tex0"), 0);
    return true;
}

inline void Ps2EndCloudProgram(int previousProgram) {
    const auto functions = CompatGlFunctions();
    if (functions.useProgram) functions.useProgram(GLuint(previousProgram));
}

inline void Ps2ReleaseCloudProgram(uint32_t& resource) {
    if (!resource) return;
    const auto functions = CompatGlFunctions();
    if (functions.deleteProgram) functions.deleteProgram(resource);
    resource = 0;
}
