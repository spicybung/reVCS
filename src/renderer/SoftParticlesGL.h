// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <cstdint>
#include "ParticleComputeGL.h"

#ifndef APIENTRY
#define APIENTRY
#endif

inline constexpr const char* SoftParticleVertex=R"GLSL(#version 120
varying vec2 particleUv;
varying vec4 particleColor;
varying float particleDepth;
void main() {
 vec4 eye=gl_ModelViewMatrix*gl_Vertex;
 particleDepth=-eye.z;
 particleUv=gl_MultiTexCoord0.xy;
 particleColor=gl_Color;
 gl_Position=gl_ProjectionMatrix*eye;
}
)GLSL";

inline constexpr const char* SoftParticleFragment=R"GLSL(#version 120
uniform sampler2D particleTexture,sceneDepth;
uniform vec3 viewportSize,viewportOrigin,projectionDepth;
uniform float fadeDistance;
uniform int textured,fadeRgb;
varying vec2 particleUv;
varying vec4 particleColor;
varying float particleDepth;
void main() {
 vec2 uv=(gl_FragCoord.xy-viewportOrigin.xy)/viewportSize.xy;
 float depth=texture2D(sceneDepth,uv).r;
 float eye=abs(projectionDepth.y/(depth*2.0-1.0+projectionDepth.x));
 float fade=depth>=1.0?1.0:clamp((eye-particleDepth)*projectionDepth.z/max(fadeDistance,.001),0.0,1.0);
 vec4 color=particleColor;
 if(textured!=0)color*=texture2D(particleTexture,particleUv);
 color.a*=fade;
 if(fadeRgb!=0)color.rgb*=fade;
 gl_FragColor=color;
}
)GLSL";

class CSoftParticlesGl {
public:
    std::string diagnostic;

    template<class GetProc>
    bool begin(const float* projection,const float* view,const void* context,GetProc getProc) {
        frameReady=false;windFrame=false;windIndex=-1;
        if(!context||!projection||!view)return false;
        if(context!=owner) {
            owner=context;program=windProgram=depthTexture=depthFramebuffer=0;
            width=height=depthFormat=0;attempted=windAttempted=false;
            if(!load(getProc))return false;
        }
        if(!program&&!attempted) {attempted=true;program=makeProgram();}
        if(!program)return false;
        const float scale=std::hypot(view[0],view[1],view[2]);
        if(!std::isfinite(scale)||scale<.0001f)return false;
        GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]<=0||viewport[3]<=0||uint64_t(viewport[2])*uint64_t(viewport[3])>16777216u)return false;
        glGetIntegerv(0x8B8D,&previousProgram);glGetIntegerv(0x84E0,&previousActive);
        activeTexture(0x84C1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousDepth);
        if(!capture(viewport)) {
            glBindTexture(GL_TEXTURE_2D,GLuint(previousDepth));activeTexture(GLenum(previousActive));return false;
        }
        selectProgram(program);
        uniform1i(location("particleTexture"),0);uniform1i(location("sceneDepth"),1);
        const GLfloat size[]={float(viewport[2]),float(viewport[3]),0};
        const GLfloat origin[]={float(viewport[0]),float(viewport[1]),0};
        const GLfloat parameters[]={projection[10],projection[14],1.0f/scale};
        uniform3fv(location("viewportSize"),1,size);uniform3fv(location("viewportOrigin"),1,origin);
        uniform3fv(location("projectionDepth"),1,parameters);
        frameUniforms={size[0],size[1],size[2],origin[0],origin[1],origin[2],parameters[0],parameters[1],parameters[2]};
        activeTexture(0x84C0);
        frameReady=true;
        return true;
    }

    template<class GetProc>
    bool prepareWind(const std::vector<CParticle>& particles,float seconds,
        const CVector& wind,GetProc getProc) {
        if(!frameReady||(windAttempted&&!windProgram))return false;
        if(!windCompute.begin(particles,seconds,wind,owner,getProc))return false;
        if(!windProgram&&!windAttempted) {windAttempted=true;windProgram=makeProgram(true);}
        if(!windProgram) {windCompute.end();return false;}
        selectProgram(windProgram);
        uniform1i(getUniformLocation(windProgram,"particleTexture"),0);
        uniform1i(getUniformLocation(windProgram,"sceneDepth"),1);
        uniform3fv(getUniformLocation(windProgram,"viewportSize"),1,frameUniforms.data());
        uniform3fv(getUniformLocation(windProgram,"viewportOrigin"),1,frameUniforms.data()+3);
        uniform3fv(getUniformLocation(windProgram,"projectionDepth"),1,frameUniforms.data()+6);
        selectProgram(program);windFrame=true;
        return true;
    }
    void selectParticle(size_t index) {windIndex=windFrame&&index<=65535?int(index):-1;}
    void material(float distance,bool texture,bool additiveRgb=false) {
        if(!frameReady)return;
        const GLuint selected=windFrame&&windIndex>=0?windProgram:program;
        selectProgram(distance>0?selected:0);
        if(distance>0) {
            uniform1f(getUniformLocation(selected,"fadeDistance"),distance);
            uniform1i(getUniformLocation(selected,"textured"),texture?1:0);
            uniform1i(getUniformLocation(selected,"fadeRgb"),additiveRgb?1:0);
            if(selected==windProgram)uniform1i(getUniformLocation(selected,"particleFlowIndex"),windIndex);
        }
    }

    void end() {
        if(!frameReady)return;
        if(windFrame)windCompute.end();
        windFrame=false;windIndex=-1;
        selectProgram(GLuint(previousProgram));activeTexture(0x84C1);
        glBindTexture(GL_TEXTURE_2D,GLuint(previousDepth));activeTexture(GLenum(previousActive));
        frameReady=false;
    }

    void release(const void* context) {
        if(context&&context==owner) {
            windCompute.release(context);
            if(windProgram&&deleteProgram)deleteProgram(windProgram);
            if(program&&deleteProgram)deleteProgram(program);
            if(depthTexture)glDeleteTextures(1,&depthTexture);
            if(depthFramebuffer&&deleteFramebuffers)deleteFramebuffers(1,&depthFramebuffer);
        }
        owner=nullptr;program=windProgram=depthTexture=depthFramebuffer=0;width=height=depthFormat=0;
        attempted=frameReady=windAttempted=windFrame=false;windIndex=-1;
    }

private:
    const void* owner=nullptr;
    GLuint program=0,windProgram=0,depthTexture=0,depthFramebuffer=0;
    CParticleComputeGl windCompute;
    std::array<GLfloat,9> frameUniforms{};
    bool windAttempted=false,windFrame=false;
    int windIndex=-1;
    int width=0,height=0,depthFormat=0;
    GLint previousProgram=0,previousActive=0,previousDepth=0;
    bool attempted=false,frameReady=false;
    GLuint (APIENTRY* createShader)(GLenum)=nullptr;
    void (APIENTRY* shaderSource)(GLuint,GLsizei,const char* const*,const GLint*)=nullptr;
    void (APIENTRY* compileShader)(GLuint)=nullptr;
    void (APIENTRY* getShaderiv)(GLuint,GLenum,GLint*)=nullptr;
    void (APIENTRY* getShaderInfoLog)(GLuint,GLsizei,GLsizei*,char*)=nullptr;
    void (APIENTRY* deleteShader)(GLuint)=nullptr;
    GLuint (APIENTRY* createProgram)()=nullptr;
    void (APIENTRY* attachShader)(GLuint,GLuint)=nullptr;
    void (APIENTRY* linkProgram)(GLuint)=nullptr;
    void (APIENTRY* getProgramiv)(GLuint,GLenum,GLint*)=nullptr;
    void (APIENTRY* getProgramInfoLog)(GLuint,GLsizei,GLsizei*,char*)=nullptr;
    void (APIENTRY* deleteProgram)(GLuint)=nullptr;
    void (APIENTRY* useProgram)(GLuint)=nullptr;
    GLint (APIENTRY* getUniformLocation)(GLuint,const char*)=nullptr;
    void (APIENTRY* uniform1i)(GLint,GLint)=nullptr;
    void (APIENTRY* uniform1f)(GLint,GLfloat)=nullptr;
    void (APIENTRY* uniform3fv)(GLint,GLsizei,const GLfloat*)=nullptr;
    void (APIENTRY* activeTexture)(GLenum)=nullptr;
    void (APIENTRY* bindBuffer)(GLenum,GLuint)=nullptr;
    void (APIENTRY* genFramebuffers)(GLsizei,GLuint*)=nullptr;
    void (APIENTRY* bindFramebuffer)(GLenum,GLuint)=nullptr;
    void (APIENTRY* framebufferTexture2D)(GLenum,GLenum,GLenum,GLuint,GLint)=nullptr;
    GLenum (APIENTRY* checkFramebufferStatus)(GLenum)=nullptr;
    void (APIENTRY* deleteFramebuffers)(GLsizei,const GLuint*)=nullptr;
    void (APIENTRY* blitFramebuffer)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum)=nullptr;
    void (APIENTRY* drawBuffers)(GLsizei,const GLenum*)=nullptr;

    GLint location(const char* name)const{return getUniformLocation(program,name);}
    void selectProgram(GLuint selected) {
#ifdef __ANDROID__
        glUseProgram(selected);
#else
        useProgram(selected);
#endif
    }

    template<class GetProc>
    bool load(GetProc getProc) {
#define REVCS_PARTICLE_PROC(member,name) member=reinterpret_cast<decltype(member)>(getProc(name));if(!member){diagnostic="Soft particle graphics entry point unavailable: " name;return false;}
        REVCS_PARTICLE_PROC(createShader,"glCreateShader");
        REVCS_PARTICLE_PROC(shaderSource,"glShaderSource");
        REVCS_PARTICLE_PROC(compileShader,"glCompileShader");
        REVCS_PARTICLE_PROC(getShaderiv,"glGetShaderiv");
        REVCS_PARTICLE_PROC(getShaderInfoLog,"glGetShaderInfoLog");
        REVCS_PARTICLE_PROC(deleteShader,"glDeleteShader");
        REVCS_PARTICLE_PROC(createProgram,"glCreateProgram");
        REVCS_PARTICLE_PROC(attachShader,"glAttachShader");
        REVCS_PARTICLE_PROC(linkProgram,"glLinkProgram");
        REVCS_PARTICLE_PROC(getProgramiv,"glGetProgramiv");
        REVCS_PARTICLE_PROC(getProgramInfoLog,"glGetProgramInfoLog");
        REVCS_PARTICLE_PROC(deleteProgram,"glDeleteProgram");
        REVCS_PARTICLE_PROC(useProgram,"glUseProgram");
        REVCS_PARTICLE_PROC(getUniformLocation,"glGetUniformLocation");
        REVCS_PARTICLE_PROC(uniform1i,"glUniform1i");
        REVCS_PARTICLE_PROC(uniform1f,"glUniform1f");
        REVCS_PARTICLE_PROC(uniform3fv,"glUniform3fv");
        REVCS_PARTICLE_PROC(activeTexture,"glActiveTexture");
        REVCS_PARTICLE_PROC(bindBuffer,"glBindBuffer");
        REVCS_PARTICLE_PROC(genFramebuffers,"glGenFramebuffers");
        REVCS_PARTICLE_PROC(bindFramebuffer,"glBindFramebuffer");
        REVCS_PARTICLE_PROC(framebufferTexture2D,"glFramebufferTexture2D");
        REVCS_PARTICLE_PROC(checkFramebufferStatus,"glCheckFramebufferStatus");
        REVCS_PARTICLE_PROC(deleteFramebuffers,"glDeleteFramebuffers");
        REVCS_PARTICLE_PROC(blitFramebuffer,"glBlitFramebuffer");
        REVCS_PARTICLE_PROC(drawBuffers,"glDrawBuffers");
#undef REVCS_PARTICLE_PROC
        return true;
    }

    GLuint makeProgram(bool wind=false) {
        std::string vertex=SoftParticleVertex,fragment=SoftParticleFragment;
        if(wind) {
            vertex.replace(0,12,"#version 430 compatibility");
            fragment.replace(0,12,"#version 430 compatibility");
            const auto main=vertex.find("void main()");
            vertex.insert(main,"layout(std430,binding=1) readonly buffer ParticleFlow {vec4 particleFlow[];};\n"
                "uniform int particleFlowIndex;\n");
            const std::string original=" vec4 eye=gl_ModelViewMatrix*gl_Vertex;";
            vertex.replace(vertex.find(original),original.size(),
                " vec4 position=gl_Vertex;\n if(particleFlowIndex>=0)position.xyz+=particleFlow[particleFlowIndex].xyz;\n"
                " vec4 eye=gl_ModelViewMatrix*position;");
        }
        const char* sources[]={vertex.c_str(),fragment.c_str()};
#ifdef __ANDROID__
        const std::string translated[]={AndroidShader(sources[0],true),AndroidShader(sources[1],false)};
        sources[0]=translated[0].c_str();sources[1]=translated[1].c_str();
#endif
        GLuint shaders[2]{};
        for(unsigned index=0;index<2;++index) {
            shaders[index]=createShader(index?0x8B30:0x8B31);
            shaderSource(shaders[index],1,&sources[index],nullptr);compileShader(shaders[index]);
            GLint status=0;getShaderiv(shaders[index],0x8B81,&status);
            if(!status) {
                char message[2048]{};getShaderInfoLog(shaders[index],sizeof(message),nullptr,message);diagnostic=message;
                for(GLuint shader:shaders)if(shader)deleteShader(shader);
                return 0;
            }
        }
        const GLuint result=createProgram();
        for(GLuint shader:shaders)attachShader(result,shader);
        linkProgram(result);
        for(GLuint shader:shaders)deleteShader(shader);
        GLint status=0;getProgramiv(result,0x8B82,&status);
        if(!status) {
            char message[2048]{};getProgramInfoLog(result,sizeof(message),nullptr,message);diagnostic=message;
            deleteProgram(result);return 0;
        }
        return result;
    }

    bool capture(const GLint* viewport) {
        GLint read=0,draw=0,unpack=0,depthBits=0,stencilBits=0;
        glGetIntegerv(0x8CAA,&read);glGetIntegerv(0x8CA6,&draw);glGetIntegerv(0x88EF,&unpack);
        glGetIntegerv(GL_DEPTH_BITS,&depthBits);glGetIntegerv(GL_STENCIL_BITS,&stencilBits);
        if(depthBits<16)return false;
        const GLint format=stencilBits?(depthBits>24?0x8CAD:0x88F0):(depthBits>24?0x8CAC:depthBits>=24?0x81A6:0x81A5);
        const GLenum type=stencilBits?(depthBits>24?0x8DAD:0x84FA):(depthBits>24?GL_FLOAT:GL_UNSIGNED_INT);
        bindBuffer(0x88EC,0);
        if(!depthTexture)glGenTextures(1,&depthTexture);
        glBindTexture(GL_TEXTURE_2D,depthTexture);
        if(width!=viewport[2]||height!=viewport[3]||depthFormat!=format) {
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexParameteri(GL_TEXTURE_2D,0x884C,GL_NONE);
            glTexImage2D(GL_TEXTURE_2D,0,format,viewport[2],viewport[3],0,stencilBits?0x84F9:GL_DEPTH_COMPONENT,type,nullptr);
            width=viewport[2];height=viewport[3];depthFormat=format;
        }
        if(!depthFramebuffer)genFramebuffers(1,&depthFramebuffer);
        bindFramebuffer(0x8D40,depthFramebuffer);
        framebufferTexture2D(0x8D40,0x8D00,GL_TEXTURE_2D,depthTexture,0);
        const GLenum none=GL_NONE;drawBuffers(1,&none);glReadBuffer(GL_NONE);
        bool valid=depthTexture&&depthFramebuffer&&checkFramebufferStatus(0x8D40)==0x8CD5;
        const GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);glDisable(GL_SCISSOR_TEST);
        if(valid) {
            bindFramebuffer(0x8CA8,GLuint(draw));bindFramebuffer(0x8CA9,depthFramebuffer);
            blitFramebuffer(viewport[0],viewport[1],viewport[0]+width,viewport[1]+height,0,0,width,height,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            valid=glGetError()==GL_NO_ERROR;
        }
        bindFramebuffer(0x8CA8,GLuint(read));bindFramebuffer(0x8CA9,GLuint(draw));bindBuffer(0x88EC,GLuint(unpack));
        if(scissor)glEnable(GL_SCISSOR_TEST);
        return valid;
    }
};
