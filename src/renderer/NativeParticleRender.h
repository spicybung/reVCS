// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "ParticleRender.h"
#include "UltraFireMesh.h"

inline void VcsDrawNativeParticle(const CParticle& particle,GLuint texture,
    const float* view,const float* projection,float nativeFieldOfView,
    const CNativeParticleRenderContext& context={},
    const CUltraFireMotion* fireMotion=nullptr) {
    CNativeParticleQuad quad;
    if(!NativeParticleQuad(particle,view,projection,nativeFieldOfView,quad,context))return;
    // # SLUS_215.90 0x1EAFCC. Keep splashes and wakes above the water.
    const bool drawOverWater=!context.psp&&
        (particle.nativeType==37||particle.nativeType==76)&&glIsEnabled(GL_DEPTH_TEST);
    if(drawOverWater)glDisable(GL_DEPTH_TEST);
    const auto blend=NativeParticleBlend(particle);
    glBlendFunc(blend==eNativeParticleBlend::Additive?GL_ONE:GL_SRC_ALPHA,
        blend==eNativeParticleBlend::Alpha?GL_ONE_MINUS_SRC_ALPHA:GL_ONE);
    if(texture) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
    else glDisable(GL_TEXTURE_2D);
    const auto color=NativeParticleColor(particle);
    glColor4ub(color[0],color[1],color[2],color[3]);
    if(fireMotion&&fireMotion->enabled&&
        (particle.kind==eParticleKind::Flame||particle.kind==eParticleKind::Explosion)) {
        glBegin(GL_TRIANGLE_STRIP);
        VisitUltraFireMesh(quad,*fireMotion,[](const auto& point,const auto& uv) {
            glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
        });
    } else {
        glBegin(GL_QUADS);
        for(size_t index=0;index<quad.vertices.size();++index) {
            glTexCoord2fv(quad.uv[index].data());
            const auto& point=quad.vertices[index];glVertex3f(point.x,point.y,point.z);
        }
    }
    glEnd();
    if(drawOverWater)glEnable(GL_DEPTH_TEST);
}

template<class TextureFor>
inline void DrawImpactSpark(const CParticle& particle, const TextureFor& textureFor,
    const float* view, const float* projection, float fieldOfView,
    const CNativeParticleRenderContext& context, float life)
{
    // # A hit with no speed needs a flash. A line starts and ends at the same spot.
    const auto& speed = particle.velocity;
    const bool moving = speed.x != 0 || speed.y != 0 || speed.z != 0;
    CParticle spark = particle;
    spark.nativeVcs = true;
    spark.nativePresentation.enabled = true;
    spark.nativePresentation.flags = moving ? 0x10u : 0u;
    spark.nativePresentation.intensity = uint8_t(255 * life);
    spark.nativeColor = {255, uint8_t(64 + 140 * life), 10, 255};
    CNativeParticleRenderContext draw;
    draw.viewport = context.viewport;
    draw.psp = context.psp;
    const GLuint texture = textureFor(moving ? "rainsmall" : "spark", true);
    VcsDrawNativeParticle(spark, texture, view, projection, fieldOfView, draw);
}

inline bool VcsDrawNativeScreenParticle(const CParticle& particle,GLuint texture,
    const CNativeParticleRenderContext& context={}) {
    GLint viewport[4]{};
    GLint savedMode=GL_MODELVIEW;
    glGetIntegerv(GL_VIEWPORT,viewport);
    glGetIntegerv(GL_MATRIX_MODE,&savedMode);
    if(viewport[2]<=0||viewport[3]<=0)return false;
    CScreenParticleQuad quad;
    if(!NativeScreenParticleQuad(particle,quad,context))return false;
    const GLboolean depthEnabled=glIsEnabled(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
    glOrtho(0,viewport[2],viewport[3],0,-1,1);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    if(texture) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);}
    else glDisable(GL_TEXTURE_2D);
    const auto blend=NativeParticleBlend(particle);
    glBlendFunc(blend==eNativeParticleBlend::Additive?GL_ONE:GL_SRC_ALPHA,
        blend==eNativeParticleBlend::Alpha?GL_ONE_MINUS_SRC_ALPHA:GL_ONE);
    const auto color=NativeParticleColor(particle);
    glColor4ub(color[0],color[1],color[2],color[3]);
    glBegin(GL_QUADS);
    for(size_t index=0;index<quad.vertices.size();++index) {
        glTexCoord2fv(quad.uv[index].data());
        glVertex3f(quad.vertices[index][0],quad.vertices[index][1],0);
    }
    glEnd();
    glMatrixMode(GL_MODELVIEW);glPopMatrix();
    glMatrixMode(GL_PROJECTION);glPopMatrix();
    glMatrixMode(GLenum(savedMode));
    if(depthEnabled)glEnable(GL_DEPTH_TEST);
    return true;
}

template<class TextureFor>
inline bool VcsDrawNativeScreenParticle(const CParticle& particle,
    bool vcs,const TextureFor& textureFor,bool psp=false,
    const CNativeParticleRenderContext& context={}) {
    if(!NativeParticleScreenSpace(particle))return false;
    GLuint texture=0;
    for(const auto* name:ParticleTextureCandidates(particle.kind,particle.nativeFrame,
        particle.nativeType,vcs,psp))
        if((texture=textureFor(name,true))!=0)break;
    return VcsDrawNativeScreenParticle(particle,texture,context);
}

template<class TextureFor>
inline void VcsDrawNativeScreenParticles(const std::vector<CParticle>& particles,
    bool vcs,const TextureFor& textureFor,bool psp=false,
    const CNativeParticleRenderContext& context={}) {
    for(size_t index:ParticleDrawOrder(particles,nullptr))
        VcsDrawNativeScreenParticle(particles[index],vcs,textureFor,psp,context);
}
