// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/events/winter/SnowFootprints.h"

inline void VcsDrawSnowFootprints(const CSnowFootprints& footprints,
    bool enabled,int area,const CVector& camera) {
    if(!enabled||area!=0||!footprints.activeCount())return;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glBegin(GL_TRIANGLES);
    for(const auto& mark:footprints.marks) {
        if(std::hypot(mark.position.x-camera.x,mark.position.y-camera.y)>90)continue;
        VisitSnowFootprint(mark,[](const auto& point,const auto& color) {
            glColor4fv(color.data());glVertex3f(point.x,point.y,point.z);
        });
    }
    glEnd();glPopAttrib();
}
