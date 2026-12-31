// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>
#include "AeroCascades.h"
#ifndef GL_MAX_TEXTURE_UNITS
#define GL_MAX_TEXTURE_UNITS 0x84E2
#endif
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE 0x884C
#endif

// # Per-actor depth map. Caster geometry is supplied in the posed model's local coordinates.
class CAeroActorShadowGl {
public:
    GLuint texture() const {return depthTexture;}
    const std::array<float,16>& matrix() const {return shadowMatrix;}
    float texel() const {return 1.0f/float(mapSize);}
    const std::array<float,16>& eyeMatrix() const {return eyeShadowMatrix;}

    template<class Point,class Draw>
    bool render(const std::vector<Point>& points,const std::array<float,3>& eyeLight,
                GLuint shadowProgram,const void* context,const Draw& draw,bool fixedFunction=false,int resolution=256,
                const std::array<float,3>* eyePosition=nullptr) {
        if (!context || (!shadowProgram&&!fixedFunction) || points.empty()) return false;
        if (context!=currentContext) {
            currentContext=context;framebuffer=depthTexture=0;unavailable=false;
        }
        if (unavailable) return false;
        resolution=std::clamp(resolution,64,1024);
        if(depthTexture&&mapSize!=resolution) {
            glDeleteTextures(1,&depthTexture);depthTexture=0;
            glDeleteFramebuffers(1,&framebuffer);framebuffer=0;
        }
        mapSize=resolution;
        GLfloat modelView[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
        const auto frame=AeroActorFrame(points,modelView,eyeLight,mapSize,eyePosition);
        if(frame.depthHalfExtent<=0.0f)return false;
        shadowMatrix=ShadowProduct(frame.projection,frame.view);
        const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        std::array<float,16> inverse{};
        if(!UnderwaterInverseViewProjection(identity.data(),modelView,inverse))return false;
        eyeShadowMatrix=ShadowProduct(shadowMatrix,inverse);
        GLint oldFramebuffer=0,oldReadFramebuffer=0,oldProgram=0,oldActive=0,oldMatrix=0,oldTexture=0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldFramebuffer);
        glGetIntegerv(0x8CAA,&oldReadFramebuffer);
        glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&oldActive);
        glGetIntegerv(GL_MATRIX_MODE,&oldMatrix);
#ifdef __ANDROID__
        GLfloat oldDepthRange[2]{};
        glGetFloatv(GL_DEPTH_RANGE,oldDepthRange);
#endif
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTexture);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        if (!depthTexture) {
            glGenTextures(1,&depthTexture);glBindTexture(GL_TEXTURE_2D,depthTexture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_NONE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,mapSize,mapSize,0,
                GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
            glGenFramebuffers(1,&framebuffer);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depthTexture,0);
#ifdef __ANDROID__
        const GLenum noColor=GL_NONE;
        glDrawBuffers(1,&noColor);glReadBuffer(GL_NONE);
#else
        glDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);
#endif
        const bool complete=framebuffer && depthTexture &&
            glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        if (complete) {
            glViewport(0,0,mapSize,mapSize);glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);glDisable(GL_FOG);
            glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
#ifdef __ANDROID__
            glDepthRangef(0.0f,1.0f);
#else
            glDepthRange(0.0,1.0);
#endif
            glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
            glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.0f,1.0f);
#ifdef __ANDROID__
            glClearDepthf(1.0f);
#else
            glClearDepth(1.0);
#endif
            glClear(GL_DEPTH_BUFFER_BIT);
            glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadMatrixf(frame.projection.data());
            glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadMatrixf(frame.view.data());
            glUseProgram(shadowProgram);
            if(shadowProgram)glUniform1i(glGetUniformLocation(shadowProgram,"tex0"),0);
            else {
                GLint textureUnits=1;
                glGetIntegerv(GL_MAX_TEXTURE_UNITS,&textureUnits);
                for(GLint unit=1;unit<textureUnits;++unit) {
                    glActiveTexture(GL_TEXTURE0+unit);glDisable(GL_TEXTURE_2D);
                }
                glActiveTexture(GL_TEXTURE0);
                glDisable(GL_LIGHTING);
                glEnable(GL_ALPHA_TEST);glAlphaFunc(GL_GREATER,.5f);
                glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
                glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
                glMatrixMode(GL_MODELVIEW);
            }
            glColor4f(1,1,1,1);
            draw();
            if(fixedFunction&&!shadowProgram) {
                glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
            }
            glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
        } else unavailable=true;
        glBindFramebuffer(0x8CA9,GLuint(oldFramebuffer));
        glBindFramebuffer(0x8CA8,GLuint(oldReadFramebuffer));
        glUseProgram(GLuint(oldProgram));glMatrixMode(GLenum(oldMatrix));
        glPopAttrib();
#ifdef __ANDROID__
        glDepthRangef(oldDepthRange[0],oldDepthRange[1]);
#endif
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,GLuint(oldTexture));
        glActiveTexture(GLenum(oldActive));
        return complete;
    }

    void release(const void* context) {
        if(context&&context==currentContext) {
            if(framebuffer)glDeleteFramebuffers(1,&framebuffer);
            if(depthTexture)glDeleteTextures(1,&depthTexture);
        }
        currentContext=nullptr;framebuffer=depthTexture=0;unavailable=false;
    }
private:
    const void* currentContext=nullptr;
    GLuint framebuffer=0,depthTexture=0;
    bool unavailable=false;
    int mapSize=256;
    std::array<float,16> shadowMatrix{},eyeShadowMatrix{};
};
