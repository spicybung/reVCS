// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "CompatShaderGL.h"
#include "UltraLowParticle.h"

struct CUltraLowParticleGl {
    CCompatGlFunctions functions;
    GLuint program=0;
    GLint parameters=-1;
    bool attempted=false;

    bool ready() {
        if(!attempted) {
            attempted=true;
            functions=CompatGlFunctions();
            if(functions.valid()&&functions.uniform3) {
                const auto fragment=UltraLowParticleFragmentSource(false);
                program=LinkCompatProgram(functions,UltraLowParticleVertexSource(),fragment.c_str());
                if(program)parameters=functions.getUniform(program,"particleParams");
            }
        }
        return program&&parameters>=0;
    }

    void draw(const CUltraLowParticleQuad& quad) const {
        functions.useProgram(program);
        functions.uniform3(parameters,quad.parameters[0],quad.parameters[1],quad.parameters[2]);
        glColor4fv(quad.tint.data());
        glBegin(GL_QUADS);
        constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
        for(size_t i=0;i<4;++i) {
            glTexCoord2fv(uv[i]);
            const auto& point=quad.vertices[i];
            glVertex3f(point.x,point.y,point.z);
        }
        glEnd();
        functions.useProgram(0);
    }

    void release() {
        if(program)functions.deleteProgram(program);
        *this={};
    }
};
