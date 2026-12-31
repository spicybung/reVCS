// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

template<class Runtime,class Texture>
void VcsDrawVcsLandingPrints(const Runtime& runtime,Texture textureFor) {
    if(runtime.landingPrints.empty()||runtime.visibleArea!=0)return;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT);
    glEnable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    const GLuint footprint=textureFor("footprint");
    const GLuint sand=textureFor("shad_ped");
    for(const auto& mark:runtime.landingPrints) {
        const GLuint texture=mark.blood?footprint:(sand?sand:footprint);
        if(!texture||mark.remaining<=0||mark.normal.z<.7f)continue;
        glBindTexture(GL_TEXTURE_2D,texture);
        const float fade=std::min(1.f,mark.remaining);
        if(mark.blood)glColor4f(100.f/255,0,0,fade);
        else glColor4f(250.f/255,250.f/255,50.f/255,5.f/255*fade);
        const float angle=mark.heading*.0174532925199433f;
        const float x=std::cos(angle),y=std::sin(angle);
        const float width=mark.blood?(mark.left?.16f:.12f):.14f;
        const float length=mark.blood?width:-.26f;
        const auto corner=[&](float u,float v) {
            const float forward=(1-2*v)*length;
            const float right=(2*u-1)*width*(mark.left?1.f:-1.f);
            const float dx=x*forward+y*right,dy=y*forward-x*right;
            const float dz=-(mark.normal.x*dx+mark.normal.y*dy)/mark.normal.z;
            glTexCoord2f(u,v);
            glVertex3f(mark.position.x+dx,mark.position.y+dy,mark.position.z+dz+.01f);
        };
        glBegin(GL_TRIANGLE_STRIP);
        corner(0,0);corner(0,1);corner(1,0);corner(1,1);
        glEnd();
    }
    glPopAttrib();
}
