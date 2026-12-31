// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cmath>
#include <algorithm>
#include "src/shaders/AeroVolume.h"
#include "AeroVolumeDepth.h"

#include "AeroVehicleLamp.h"

inline constexpr const char* VehicleVolumeVertex=R"GLSL(#version 120
varying vec2 uv;
void main(){gl_Position=gl_Vertex;uv=gl_MultiTexCoord0.xy;}
)GLSL";

class CAeroVehicleVolumeGl {
public:
    static constexpr unsigned MaxLamps=4;
    static constexpr int ShadowSize=128;
    template<class DrawWorld>
    bool draw(const std::array<CAeroVehicleVolumeLamp,MaxLamps>& lamps,unsigned count,
        GLuint depth,int width,int height,const float* projection,const float* view,
        const void* context,DrawWorld drawWorld,bool highScattering=false) {
        if(!count||count>MaxLamps||!depth||width<=0||height<=0||!projection||!view||!context)return false;
        if(context!=currentContext){
            currentContext=context;reset();
            GLint framebuffer=0,renderbuffer=0,texture=0,unpack=0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING,&framebuffer);glGetIntegerv(GL_RENDERBUFFER_BINDING,&renderbuffer);
#ifndef __ANDROID__
            GLint readFramebuffer=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&readFramebuffer);
#endif
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
            const bool ready=initialize();
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(unpack));glBindTexture(GL_TEXTURE_2D,GLuint(texture));
            glBindRenderbuffer(GL_RENDERBUFFER,GLuint(renderbuffer));glBindFramebuffer(GL_FRAMEBUFFER,GLuint(framebuffer));
#ifndef __ANDROID__
            glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(readFramebuffer));
#endif
            if(!ready)return false;
        }
        if(!volumeProgram||!compositeProgram)return false;
        float inverseProjection[16],inverseView[16];
        if(!inverseMatrix(projection,inverseProjection)||!inverseMatrix(view,inverseView))return false;
        const float scale=std::hypot(view[0],view[1],view[2]);if(!std::isfinite(scale)||scale<.0001f)return false;
        GLint oldFramebuffer=0,oldProgram=0,oldActive=0,oldMatrix=0,viewport[4]{},oldTexture[2]{};
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldFramebuffer);glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);
#ifndef __ANDROID__
        GLint oldReadFramebuffer=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&oldReadFramebuffer);
#endif
        glGetIntegerv(GL_ACTIVE_TEXTURE,&oldActive);glGetIntegerv(GL_MATRIX_MODE,&oldMatrix);
        glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]!=width||viewport[3]!=height)return false;
        for(unsigned unit=0;unit<2;++unit){glActiveTexture(GL_TEXTURE0+unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTexture[unit]);}
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,depth);
#ifndef __ANDROID__
        if(!CaptureVolumeDepth(depth,depthResolve,viewport)){
            glPopAttrib();glActiveTexture(GLenum(oldActive));return false;
        }
#endif
        glMatrixMode(GL_PROJECTION);glPushMatrix();glMatrixMode(GL_MODELVIEW);glPushMatrix();
        bool composited=false;
        std::array<std::array<float,16>,MaxLamps> eyeToShadow{};
        for(unsigned index=0;index<count;++index){
            const auto& lamp=lamps[index];
            glBindFramebuffer(GL_FRAMEBUFFER,shadowFramebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,shadowTextures[index],0);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){count=0;break;}
            glViewport(0,0,ShadowSize,ShadowSize);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
            glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
            glClearColor(1,1,1,1);
#ifdef __ANDROID__
            glClearDepthf(1.0f);
#else
            glClearDepth(1.0);
#endif
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            constexpr double nearPlane=.08;
            const double edge=nearPlane*lamp.halfAngleTan;
            glMatrixMode(GL_PROJECTION);glLoadIdentity();
            glFrustum(-edge,edge,-edge,edge,nearPlane,lamp.range);
            glMatrixMode(GL_MODELVIEW);glLoadIdentity();
            const CVector eye{lamp.position[0],lamp.position[1],lamp.position[2]};
            const CVector target{eye.x+lamp.direction[0],eye.y+lamp.direction[1],eye.z+lamp.direction[2]};
            lookAt(eye,target,std::abs(lamp.direction[2])>.94f?CVector{0,1,0}:CVector{0,0,1});
            double shadowProjection[16],shadowView[16];
            glGetDoublev(GL_PROJECTION_MATRIX,shadowProjection);glGetDoublev(GL_MODELVIEW_MATRIX,shadowView);
            float p[16],v[16],combined[16];for(unsigned k=0;k<16;++k){p[k]=float(shadowProjection[k]);v[k]=float(shadowView[k]);}
            multiplyMatrices(v,inverseView,combined);multiplyMatrices(p,combined,eyeToShadow[index].data());
            drawWorld(shadowProjection,shadowView);
        }
        if(count){
            const int targetWidth=std::max(1,(width+3)/4),targetHeight=std::max(1,(height+3)/4);
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,volumeTexture);
            if(targetWidth!=volumeWidth||targetHeight!=volumeHeight){
                volumeWidth=targetWidth;volumeHeight=targetHeight;
                GLint unpack=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,volumeWidth,volumeHeight,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(unpack));
            }
            glBindFramebuffer(GL_FRAMEBUFFER,volumeFramebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,volumeTexture,0);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
                glViewport(0,0,volumeWidth,volumeHeight);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
                glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
                glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);
                glUseProgram(volumeProgram);glUniform1i(glGetUniformLocation(volumeProgram,"sceneDepth"),0);
                glUniform1i(glGetUniformLocation(volumeProgram,"lampShadow"),1);
                glUniformMatrix4fv(glGetUniformLocation(volumeProgram,"inverseProjection"),1,GL_FALSE,inverseProjection);
                glUniformMatrix4fv(glGetUniformLocation(volumeProgram,"eyeToWorld"),1,GL_FALSE,inverseView);
                glUniform1f(glGetUniformLocation(volumeProgram,"worldPerEye"),1.0f/scale);
                glUniform1i(glGetUniformLocation(volumeProgram,"highScattering"),highScattering?1:0);
                glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,depth);
                for(unsigned index=0;index<count;++index){
                    const auto& lamp=lamps[index];float point[3]{},direction[3]{};
                    for(unsigned axis=0;axis<3;++axis){point[axis]=view[axis]*lamp.position[0]+view[4+axis]*lamp.position[1]+view[8+axis]*lamp.position[2]+view[12+axis];
                        direction[axis]=view[axis]*lamp.direction[0]+view[4+axis]*lamp.direction[1]+view[8+axis]*lamp.direction[2];}
                    glUniform3fv(glGetUniformLocation(volumeProgram,"lightPosition"),1,point);
                    glUniform3fv(glGetUniformLocation(volumeProgram,"lightDirection"),1,direction);
                    glUniform3fv(glGetUniformLocation(volumeProgram,"lightColor"),1,lamp.color.data());
                    glUniformMatrix4fv(glGetUniformLocation(volumeProgram,"eyeToShadow"),1,GL_FALSE,eyeToShadow[index].data());
                    glUniform1f(glGetUniformLocation(volumeProgram,"range"),lamp.range*scale);
                    glUniform1f(glGetUniformLocation(volumeProgram,"cosOuter"),1.0f/std::sqrt(1.0f+lamp.halfAngleTan*lamp.halfAngleTan));
                    glUniform1f(glGetUniformLocation(volumeProgram,"intensity"),lamp.intensity);
                    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,shadowTextures[index]);
                    quad();
                }
                glBindFramebuffer(GL_FRAMEBUFFER,GLuint(oldFramebuffer));glViewport(viewport[0],viewport[1],width,height);
                glUseProgram(compositeProgram);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,volumeTexture);
                glUniform1i(glGetUniformLocation(compositeProgram,"volumeTexture"),0);
                glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,depth);
                glUniform1i(glGetUniformLocation(compositeProgram,"sceneDepth"),1);
                const GLfloat size[]={float(volumeWidth),float(volumeHeight),0};
                glUniform3fv(glGetUniformLocation(compositeProgram,"volumeSize"),1,size);
                glUniformMatrix4fv(glGetUniformLocation(compositeProgram,"inverseProjection"),1,GL_FALSE,inverseProjection);
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);quad();
                composited=true;
            }
        }
        glUseProgram(GLuint(oldProgram));glBindFramebuffer(GL_FRAMEBUFFER,GLuint(oldFramebuffer));
#ifndef __ANDROID__
        glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(oldReadFramebuffer));
#endif
        glMatrixMode(GL_MODELVIEW);glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GLenum(oldMatrix));
        glPopAttrib();
        for(unsigned unit=0;unit<2;++unit){glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,GLuint(oldTexture[unit]));}
        glActiveTexture(GLenum(oldActive));return composited;
    }
    void release(const void* context){if(context&&context==currentContext){
        if(volumeProgram)glDeleteProgram(volumeProgram);if(compositeProgram)glDeleteProgram(compositeProgram);
        if(shadowTextures[0])glDeleteTextures(MaxLamps,shadowTextures.data());
        if(volumeTexture)glDeleteTextures(1,&volumeTexture);if(shadowDepth)glDeleteRenderbuffers(1,&shadowDepth);
        if(depthResolve)glDeleteFramebuffers(1,&depthResolve);
        if(shadowFramebuffer)glDeleteFramebuffers(1,&shadowFramebuffer);if(volumeFramebuffer)glDeleteFramebuffers(1,&volumeFramebuffer);
    }currentContext=nullptr;reset();}
private:
    const void* currentContext=nullptr;GLuint volumeProgram=0,compositeProgram=0;
    GLuint depthResolve=0,shadowFramebuffer=0,shadowDepth=0,volumeFramebuffer=0,volumeTexture=0;
    std::array<GLuint,MaxLamps> shadowTextures{};int volumeWidth=0,volumeHeight=0;
    void reset(){volumeProgram=compositeProgram=depthResolve=shadowFramebuffer=shadowDepth=volumeFramebuffer=volumeTexture=0;shadowTextures={};volumeWidth=volumeHeight=0;}
    static void quad(){glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(-1,-1);glTexCoord2f(1,0);glVertex2f(1,-1);glTexCoord2f(1,1);glVertex2f(1,1);glTexCoord2f(0,1);glVertex2f(-1,1);glEnd();}
    static GLuint shader(GLenum type,const char* source){
#ifdef __ANDROID__
        const std::string translated=AndroidShader(source,type==GL_VERTEX_SHADER);
        source=translated.c_str();
#endif
        GLuint object=glCreateShader(type);glShaderSource(object,1,&source,nullptr);glCompileShader(object);GLint ok=0;glGetShaderiv(object,GL_COMPILE_STATUS,&ok);if(!ok){glDeleteShader(object);return 0;}return object;}
    static GLuint compile(const char* fragment){GLuint v=shader(GL_VERTEX_SHADER,VehicleVolumeVertex),f=shader(GL_FRAGMENT_SHADER,fragment);if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return 0;}GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return 0;}return p;}
    bool initialize(){volumeProgram=compile(VehicleVolumeFragment.c_str());compositeProgram=compile(AeroVolumeComposite);if(!volumeProgram||!compositeProgram)return false;
        glGenFramebuffers(1,&shadowFramebuffer);glGenRenderbuffers(1,&shadowDepth);glBindRenderbuffer(GL_RENDERBUFFER,shadowDepth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,ShadowSize,ShadowSize);
        glBindFramebuffer(GL_FRAMEBUFFER,shadowFramebuffer);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,shadowDepth);
        glGenTextures(MaxLamps,shadowTextures.data());for(GLuint texture:shadowTextures){glBindTexture(GL_TEXTURE_2D,texture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,ShadowSize,ShadowSize,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);}
        glGenFramebuffers(1,&volumeFramebuffer);glGenTextures(1,&volumeTexture);glBindTexture(GL_TEXTURE_2D,volumeTexture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);return true;
    }
};
