// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleUnderglow.h"

namespace StreetLighting {
inline void drawExhausts(const Effect& effect) {
    // # A closed ring keeps the hot core visible from directly behind the vehicle.
    constexpr std::array<std::array<float,2>,8> ring{{
        {1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},
        {-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}
    }};
    glDisable(GL_TEXTURE_2D);
    glPushAttrib(GL_LIGHTING_BIT);
    glShadeModel(GL_SMOOTH);
    glBegin(GL_TRIANGLES);
    for(size_t index=0;index<effect.exhaustCount;++index) {
        const auto& nozzle=effect.exhausts[index];
        const auto vertex=[&](float t,float x,float z,float red,float green,float alpha) {
            Point p{};
            for(size_t axis=0;axis<3;++axis)p[axis]=nozzle[axis]-
                effect.forward[axis]*t*effect.jetLength+effect.right[axis]*x+effect.up[axis]*z;
            glColor4f(red,green,1,alpha*effect.boost);
            glVertex3fv(p.data());
        };
        const auto rim=[&](size_t i) {
            const auto& edge=ring[i%ring.size()];
            vertex(.19f,edge[0]*effect.jetRadius,edge[1]*effect.jetRadius,.025f,.24f,.46f);
        };
        for(size_t i=0;i<ring.size();++i) {
            vertex(0,0,0,.62f,.96f,1);rim(i);rim(i+1);
            rim(i);rim(i+1);vertex(1,0,0,0,.04f,0);
        }
    }
    glEnd();
    glPopAttrib();
}

// # Runs at the end of the projected shadow pass, with its depth and texture state saved.
template<class Texture>
void drawStreetEffects(const CGame& runtime,const CScriptWorld& world,
    const std::vector<CTrafficActor>& actors,size_t assetCount,const CVector& eye,
    const CWorld& nativeWorld,const Texture& textureFor) {
    GLuint mask=0;
    visit(runtime,world,actors,assetCount,eye,[&](const Effect& effect) {
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glDepthFunc(GL_LEQUAL);
        if(effect.neon>0) {
            if(!mask)mask=textureFor("shad_exp");
            if(mask) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D,mask);
                glColor4f(effect.color[0],effect.color[1],effect.color[2],.83f*effect.neon);
                glBegin(GL_TRIANGLES);
                for(const auto& strip:effect.strips)
                    VisitNativeActorShadow(strip,nativeWorld,[](const auto& triangle) {
                        for(const auto& vertex:triangle) {
                            glTexCoord2f(vertex.uv[0],vertex.uv[1]);
                            glVertex3fv(vertex.position.data());
                        }
                    });
                glEnd();
            }
        }
        if(effect.boost>0)drawExhausts(effect);
    });
}
}
