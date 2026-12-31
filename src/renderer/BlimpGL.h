// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "BlimpModel.h"
#include "src/core/Blimp.h"
#include "src/core/Sky.h"
#include <limits>

namespace BlimpGraphics {

struct Resources {
    bool attempted=false;
    CBlimpAssets models;
    std::vector<GLuint> textures;
};

inline Resources& resources() {
    static Resources data;
    return data;
}

inline void release() {
    auto& data=resources();
    if(!data.textures.empty())glDeleteTextures(GLsizei(data.textures.size()),data.textures.data());
    data={};
}

inline void load(Resources& data) {
    data.attempted=true;
    if(!VcsLoadBlimpAssets(data.models))return;
    for(const auto& image:data.models.textures) {
        GLuint texture=0;
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        data.textures.push_back(texture);
    }
    data.models.textures.clear();
}

inline void draw(const VcsBlimp::State& flight,const CVector& eye,
                 const CSkyState& sky,float hour,float farClip) {
    if(!flight.active || farClip<=0)return;
    const auto& p=flight.position;
    const float distance=std::hypot(p.x-eye.x,p.y-eye.y,p.z-eye.z);
    if(!(distance<VcsBlimp::updateDistance))return;
    const bool night=hour>=19.f || hour<6.f;
    float alpha=std::clamp((VcsBlimp::updateDistance-distance)/250.f,0.f,1.f);
    if(flight.grounded)alpha*=std::clamp(float(VcsBlimp::wreckLifetime-flight.impactAge)/2.f,0.f,1.f);
    const float haze=std::clamp((distance-225.f)/2050.f,0.f,.78f);
    // # Keep the angular size of distant aircraft on profiles with a short world far plane.
    const float depthScale=std::min(1.f,farClip*.998f/(distance+VcsBlimp::halfLength+1.f));
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_COLOR_BUFFER_BIT |
                 GL_POLYGON_BIT | GL_DEPTH_BUFFER_BIT | GL_LIGHTING_BIT);
    auto& data=resources();
    if(!data.attempted)load(data);
    const auto& model=night?data.models.night:data.models.day;
    float groundOffset=0.f;
    if(flight.grounded) {
        // # Day and night meshes sample different points on the folded envelope.
        float lowest=std::numeric_limits<float>::infinity();
        for(const auto& batch:model.batches) {
            for(const auto& vertex:batch.vertices) {
                const auto point=VcsBlimp::transform(flight,{vertex.x,vertex.y,vertex.z});
                lowest=std::min(lowest,point.z);
            }
        }
        if(std::isfinite(lowest))groundOffset=p.z+VcsBlimp::Detail::bottom(flight)-lowest;
    }
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(alpha>=.999f?GL_TRUE:GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    for(const auto& batch:model.batches) {
        if(batch.texture>=0 && size_t(batch.texture)<data.textures.size()) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,data.textures[batch.texture]);
        } else glDisable(GL_TEXTURE_2D);
        glBegin(GL_TRIANGLES);
        for(const auto& vertex:batch.vertices) {
            const auto point=VcsBlimp::transform(flight,{vertex.x,vertex.y,vertex.z});
            const auto n=VcsBlimp::rotate(flight,{vertex.nx,vertex.ny,vertex.nz});
            const float sun=std::max(0.f,n.x*sky.sunDirectionX+n.y*sky.sunDirectionY+n.z*sky.sunDirectionZ);
            const auto channel=[&](unsigned shift,float ambient,float light,float fog) {
                const float prelit=float((vertex.color>>shift)&255u)/255.f;
                const float illumination=night?1.f:std::clamp(.52f+ambient*.53f+sun*light*.42f,.54f,1.1f);
                const float charred=.38f+flight.inflation*.62f;
                return prelit*illumination*charred*(1.f-haze)+fog*haze;
            };
            glColor4f(channel(0,sky.objectAmbient.r,sky.directional.r,sky.fog.r),
                      channel(8,sky.objectAmbient.g,sky.directional.g,sky.fog.g),
                      channel(16,sky.objectAmbient.b,sky.directional.b,sky.fog.b),
                      alpha*float(vertex.color>>24)/255.f);
            glTexCoord2f(vertex.u,vertex.v);
            glVertex3f(eye.x+(point.x-eye.x)*depthScale,eye.y+(point.y-eye.y)*depthScale,
                       eye.z+(point.z+groundOffset-eye.z)*depthScale);
        }
        glEnd();
    }
    glPopAttrib();
}
}
