// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "HeatHaze.h"

inline constexpr const char* HeatHazeVertexGl=R"GLSL(#version 120
varying vec2 uv,warped;
void main() {
 gl_Position=gl_Vertex;
 uv=gl_Vertex.xy*.5+.5;
 warped=gl_MultiTexCoord0.xy;
}
)GLSL";

inline constexpr const char* HeatHazeFragmentGl=R"GLSL(#version 120
uniform sampler2D sceneTexture,depthTexture;
uniform vec4 parameters;
uniform int maskPass;
varying vec2 uv,warped;

float metres(float depth) {
 return parameters.x/max(parameters.y-depth,1.e-8);
}
void main() {
 if(maskPass!=0) { gl_FragColor=vec4(0.0);return; }
 vec2 pixel=parameters.zw;
 float depth=texture2D(depthTexture,uv).r;
 float fade=smoothstep(55.,145.,metres(depth));
 if(fade<=0.)discard;
 vec2 delta=(warped-uv)*fade;
 vec2 probe=uv+delta;
 float sampleDepth=texture2D(depthTexture,probe).r;
 if(depth>=1.&&sampleDepth>=1.)discard;
 // Slightly expand or contract the silhouette when refraction crosses a distant edge.
 float edge=smoothstep(.08,.35,abs(depth-sampleDepth)/max(parameters.y-min(depth,sampleDepth),1.e-8));
 vec2 shifted=clamp(uv+delta*(1.+.20*edge),pixel*.5,vec2(1.)-pixel*.5);
 // A bilinear colour fetch must not pull a nearby actor into the background.
 vec2 p=(floor(shifted/pixel-.5)+.5)*pixel;
 float front=min(min(texture2D(depthTexture,p).r,texture2D(depthTexture,p+vec2(pixel.x,0.)).r),
                 min(texture2D(depthTexture,p+vec2(0.,pixel.y)).r,texture2D(depthTexture,p+pixel).r));
 vec2 travel=abs(shifted-uv)/pixel;
 if(max(travel.x,travel.y)>1.)
     front=min(front,texture2D(depthTexture,(uv+shifted)*.5).r);
 float guard=smoothstep(55.,145.,metres(min(front,sampleDepth)));
 if(guard<=0.)discard;
 gl_FragColor=mix(texture2D(sceneTexture,uv),texture2D(sceneTexture,shifted),min(1.,guard/fade));
}
)GLSL";

template<class SelectMask>
void VcsDrawHeatHazeGl(const CHeatHazeFrame& frame,int width,int height,SelectMask selectMask) {
    GLint bits=0;
    glGetIntegerv(GL_STENCIL_BITS,&bits);
    const GLuint bit=0x20;
    if(bits>=6) {
        // Mark the far side of a 55 m plane. Replace only our bit within this viewport.
        const float z=2.f*(frame.depthBias-frame.depthNumerator/55.f)-1.f;
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);
        glEnable(GL_STENCIL_TEST);glStencilMask(bit);
        glStencilFunc(GL_ALWAYS,GLint(bit),bit);
        glStencilOp(GL_KEEP,GL_ZERO,GL_REPLACE);
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        selectMask(true);
        glBegin(GL_TRIANGLE_STRIP);
        glVertex3f(-1,-1,z);glVertex3f(1,-1,z);glVertex3f(-1,1,z);glVertex3f(1,1,z);
        glEnd();
        glDisable(GL_DEPTH_TEST);
        glStencilFunc(GL_EQUAL,GLint(bit),bit);
        glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);glStencilMask(0);
    }
    selectMask(false);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
    HeatHazeMesh(frame,width,height,[](const CHeatHazeVertex* strip,unsigned count) {
        glBegin(GL_TRIANGLE_STRIP);
        for(unsigned i=0;i<count;++i) {
            const auto& v=strip[i];
            glTexCoord2f(v.u,v.v);
            glVertex2f(2*v.x-1,2*v.y-1);
        }
        glEnd();
    });
    if(bits>=6) {
        GLint viewport[4]{};
        glGetIntegerv(GL_VIEWPORT,viewport);
        glEnable(GL_SCISSOR_TEST);
        glScissor(viewport[0],viewport[1],width,height);
        glStencilMask(bit);glClearStencil(0);glClear(GL_STENCIL_BUFFER_BIT);
    }
}
