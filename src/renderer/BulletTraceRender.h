// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponVisuals.h"
#include "UltraLowBulletTrail.h"

inline void VcsDrawWeaponTraces(const std::vector<CWeaponTrace>& traces,
    bool emission=false,bool matrixTrail=false,bool blueRider=false) {
    if(traces.empty())return;
    float view[16]{};
    glGetFloatv(GL_MODELVIEW_MATRIX,view);
    glPushAttrib(GL_ENABLE_BIT|GL_LINE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glDepthMask(GL_FALSE);
    if(matrixTrail) {
        constexpr size_t maximumVisibleTrails=16;
        const size_t first=traces.size()>maximumVisibleTrails?traces.size()-maximumVisibleTrails:0;
        glDisable(GL_CULL_FACE);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glBegin(GL_TRIANGLES);
        for(size_t index=first;index<traces.size();++index) {
            const bool blue=blueRider&&traces[index].riderFire;
            VcsUltraLowBulletTrail(traces[index],view,[blue](const CUltraLowBulletTrailVertex& vertex) {
                if(blue)glColor4ub(vertex.color[0]/5,vertex.color[1]*2/3,vertex.color[2],vertex.color[3]);
                else glColor4ub(vertex.color[0],vertex.color[1],vertex.color[2],vertex.color[3]);
                glVertex3f(vertex.position.x,vertex.position.y,vertex.position.z);
            });
        }
        glEnd();
        glPopAttrib();
        return;
    }
    for(const auto& trace:traces) {
        {
            const bool blue=blueRider&&trace.riderFire;
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glBegin(GL_TRIANGLES);
            VcsBulletTraceTriangles(trace,view,[blue](const CBulletTraceVertex& vertex) {
                if(blue)glColor4ub(34,152,255,vertex.alpha);
                else glColor4ub(255,152,34,vertex.alpha);
                glVertex3f(vertex.position.x,vertex.position.y,vertex.position.z);
            });
            glEnd();
            if(emission) {
                auto glow=trace;glow.radiusScale*=3.0f;
                glBlendFunc(GL_SRC_ALPHA,GL_ONE);
                glBegin(GL_TRIANGLES);
                VcsBulletTraceTriangles(glow,view,[blue](const CBulletTraceVertex& vertex) {
                    const auto alpha=uint8_t(float(vertex.alpha)*.20f);
                    if(blue)glColor4ub(24,115,255,alpha);
                    else glColor4ub(255,143,40,alpha);
                    glVertex3f(vertex.position.x,vertex.position.y,vertex.position.z);
                });
                glEnd();
            }
        }
    }
    glPopAttrib();
}
