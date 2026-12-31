// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif

#include "src/shaders/AeroVolume.h"
#include "AeroVolumeDepth.h"

#include "AeroVolumeLight.h"

inline constexpr const char* AeroLocalVolumeVertex=R"GLSL(#version 120
varying vec2 uv;
void main(){gl_Position=gl_Vertex;uv=gl_MultiTexCoord0.xy;}
)GLSL";

class CAeroLocalVolumeGl {
public:
    static constexpr unsigned MaxLights=CAeroLocalVolumeSelection::Maximum;
    bool draw(const std::array<CAeroLocalVolumeLight,MaxLights>& lights,unsigned count,
        GLuint depth,int width,int height,const float* projection,const float* view,const void* context,bool highScattering=false) {
        if(!count||count>MaxLights||!depth||width<=0||height<=0||!projection||!view||!context)return false;
        if(context!=currentContext){
            currentContext=context;
            integrateProgram=compile(AeroLocalVolumeIntegrate.c_str());
            compositeProgram=compile(AeroVolumeComposite);
            framebuffer=texture=depthResolve=0;targetWidth=targetHeight=0;
        }
        if(!integrateProgram||!compositeProgram)return false;
        float inverseProjection[16],inverseView[16];
        if(!inverseMatrix(projection,inverseProjection)||!inverseMatrix(view,inverseView))return false;
        const float scale=std::hypot(view[0],view[1],view[2]);
        if(!std::isfinite(scale)||scale<.0001f)return false;
        GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]!=width||viewport[3]!=height)return false;
        GLint oldProgram=0,oldActive=0,oldTextures[2]{},oldUnpack=0,scissor[4]{};
        glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);glGetIntegerv(GL_ACTIVE_TEXTURE,&oldActive);
#ifdef __ANDROID__
        GLint oldFramebuffer=0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldFramebuffer);
#else
        GLint oldReadFramebuffer=0,oldDrawFramebuffer=0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&oldReadFramebuffer);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&oldDrawFramebuffer);
#endif
        const auto restoreFramebuffer=[&](){
#ifdef __ANDROID__
            glBindFramebuffer(GL_FRAMEBUFFER,GLuint(oldFramebuffer));
#else
            glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(oldReadFramebuffer));
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(oldDrawFramebuffer));
#endif
        };
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&oldUnpack);
        const bool scissorEnabled=glIsEnabled(GL_SCISSOR_TEST)==GL_TRUE;
        if(scissorEnabled)glGetIntegerv(GL_SCISSOR_BOX,scissor);
        for(unsigned unit=0;unit<2;++unit){
            glActiveTexture(GL_TEXTURE0+unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTextures[unit]);
        }
        glActiveTexture(GL_TEXTURE0);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glBindTexture(GL_TEXTURE_2D,depth);
        bool ready=true;
#ifndef __ANDROID__
        ready=CaptureVolumeDepth(depth,depthResolve,viewport);
#endif
        if(!framebuffer)glGenFramebuffers(1,&framebuffer);
        if(!texture)glGenTextures(1,&texture);
        const int newWidth=std::max(1,(width+3)/4),newHeight=std::max(1,(height+3)/4);
        if(ready&&framebuffer&&texture){
            if(newWidth!=targetWidth||newHeight!=targetHeight){
                glBindTexture(GL_TEXTURE_2D,texture);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,newWidth,newHeight,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
                glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(oldUnpack));
                targetWidth=newWidth;targetHeight=newHeight;
            }
            glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
            ready=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        } else ready=false;
        const auto restore=[&](){
            restoreFramebuffer();glUseProgram(GLuint(oldProgram));glPopAttrib();
            for(unsigned unit=0;unit<2;++unit){
                glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,GLuint(oldTextures[unit]));
            }
            glActiveTexture(GLenum(oldActive));
        };
        if(!ready){restore();return false;}
        glViewport(0,0,targetWidth,targetHeight);
        glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_ALPHA_TEST);
        glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);glDisable(GL_BLEND);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(integrateProgram);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,depth);
        glUniform1i(glGetUniformLocation(integrateProgram,"sceneDepth"),1);
        glUniform1i(glGetUniformLocation(integrateProgram,"lightCount"),int(count));
        glUniform1i(glGetUniformLocation(integrateProgram,"highScattering"),highScattering?1:0);
        glUniform1f(glGetUniformLocation(integrateProgram,"worldPerEye"),1.0f/scale);
        glUniformMatrix4fv(glGetUniformLocation(integrateProgram,"inverseProjection"),1,GL_FALSE,inverseProjection);
        glUniformMatrix4fv(glGetUniformLocation(integrateProgram,"eyeToWorld"),1,GL_FALSE,inverseView);
        std::array<GLfloat,MaxLights*3> positions{},directions{},colors{},ranges{};
        for(unsigned index=0;index<count;++index){
            const auto& light=lights[index];
            for(unsigned axis=0;axis<3;++axis){
                const size_t slot=index*3+axis;
                positions[slot]=view[axis]*light.position[0]+view[4+axis]*light.position[1]+
                    view[8+axis]*light.position[2]+view[12+axis];
                directions[slot]=(view[axis]*light.direction[0]+view[4+axis]*light.direction[1]+
                    view[8+axis]*light.direction[2])/scale;
                colors[slot]=light.color[axis];
            }
            ranges[index*3]=light.radius*scale;
            ranges[index*3+1]=light.packedCutoff(scale);
            ranges[index*3+2]=light.scatteringStrength;
        }
        glUniform3fv(glGetUniformLocation(integrateProgram,"lightPosition[0]"),count,positions.data());
        glUniform3fv(glGetUniformLocation(integrateProgram,"lightDirection[0]"),count,directions.data());
        glUniform3fv(glGetUniformLocation(integrateProgram,"lightColor[0]"),count,colors.data());
        glUniform3fv(glGetUniformLocation(integrateProgram,"lightRange[0]"),count,ranges.data());
        quad();
        restoreFramebuffer();glViewport(viewport[0],viewport[1],width,height);
        if(scissorEnabled){glEnable(GL_SCISSOR_TEST);glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);}
        else glDisable(GL_SCISSOR_TEST);
        glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
        glUseProgram(compositeProgram);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
        glUniform1i(glGetUniformLocation(compositeProgram,"volumeTexture"),0);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,depth);
        glUniform1i(glGetUniformLocation(compositeProgram,"sceneDepth"),1);
        const GLfloat size[]={float(targetWidth),float(targetHeight),0};
        glUniform3fv(glGetUniformLocation(compositeProgram,"volumeSize"),1,size);
        glUniformMatrix4fv(glGetUniformLocation(compositeProgram,"inverseProjection"),1,GL_FALSE,inverseProjection);
        quad();
        restore();
        return true;
    }
    void release(const void* context){
        if(context&&context==currentContext){
            if(integrateProgram)glDeleteProgram(integrateProgram);
            if(compositeProgram)glDeleteProgram(compositeProgram);
            if(texture)glDeleteTextures(1,&texture);
            if(depthResolve)glDeleteFramebuffers(1,&depthResolve);
            if(framebuffer)glDeleteFramebuffers(1,&framebuffer);
        }
        currentContext=nullptr;integrateProgram=compositeProgram=framebuffer=texture=depthResolve=0;
        targetWidth=targetHeight=0;
    }
private:
    const void* currentContext=nullptr;
    GLuint integrateProgram=0,compositeProgram=0,framebuffer=0,texture=0,depthResolve=0;
    int targetWidth=0,targetHeight=0;
    static void quad(){glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(-1,-1);glTexCoord2f(1,0);glVertex2f(1,-1);
        glTexCoord2f(1,1);glVertex2f(1,1);glTexCoord2f(0,1);glVertex2f(-1,1);glEnd();}
    static GLuint shader(GLenum type,const char* source){
#ifdef __ANDROID__
        const std::string translated=AndroidShader(source,type==GL_VERTEX_SHADER);
        source=translated.c_str();
#endif
        GLuint object=glCreateShader(type);glShaderSource(object,1,&source,nullptr);glCompileShader(object);
        GLint ok=0;glGetShaderiv(object,GL_COMPILE_STATUS,&ok);if(!ok){glDeleteShader(object);return 0;}return object;
    }
    static GLuint compile(const char* fragmentSource){
        const GLuint vertex=shader(GL_VERTEX_SHADER,AeroLocalVolumeVertex);
        const GLuint fragment=shader(GL_FRAGMENT_SHADER,fragmentSource);
        if(!vertex||!fragment){if(vertex)glDeleteShader(vertex);if(fragment)glDeleteShader(fragment);return 0;}
        const GLuint result=glCreateProgram();glAttachShader(result,vertex);glAttachShader(result,fragment);glLinkProgram(result);
        glDeleteShader(vertex);glDeleteShader(fragment);GLint ok=0;glGetProgramiv(result,GL_LINK_STATUS,&ok);
        if(!ok){glDeleteProgram(result);return 0;}return result;
    }
};
