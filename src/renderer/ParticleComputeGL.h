// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/shaders/ShaderText.h"

#include "ParticleField.h"
#include <cstddef>
#include "GLVersion.h"
#include <string>

#ifndef APIENTRY
#define APIENTRY
#endif

inline const std::string ParticleComputeSourceStorage=VcsShaderText({
R"GLSL(#version 430 compatibility
#define float3 vec3
#define float4 vec4
)GLSL",
#include "revcs_particle_flow_literal.inc"
R"GLSL(
struct ParticleFlowInput {vec4 positionAge;vec4 velocityCoupling;};
layout(std430,binding=0) readonly buffer ParticleInput {ParticleFlowInput particleInput[];};
layout(std430,binding=1) writeonly buffer ParticleOutput {vec4 particleOutput[];};
uniform vec4 windTime;
uniform uint particleCount;
layout(local_size_x=64) in;
void main() {
 uint index=gl_GlobalInvocationID.x;
 if(index>=particleCount)return;
 particleOutput[index]=vec4(particleFlowDisplacement(particleInput[index].positionAge,
     particleInput[index].velocityCoupling,windTime),0.0);
}
)GLSL",
});
inline const char* const ParticleComputeSource=ParticleComputeSourceStorage.c_str();

class CParticleComputeGl {
public:
    std::string diagnostic;

    template<class GetProc>
    bool begin(const std::vector<CParticle>& particles,float seconds,
        const CVector& wind,const void* context,GetProc getProc) {
        active=false;
#ifdef __ANDROID__
        (void)particles;(void)seconds;(void)wind;(void)context;(void)getProc;
        return false;
#else
        if(!context||particles.empty()||particles.size()>65536||!std::isfinite(seconds)||
            !std::isfinite(wind.x)||!std::isfinite(wind.y)||!std::isfinite(wind.z))return false;
        if(context!=owner) {
            owner=context;program=0;buffers={};attempted=true;
            int major=0,minor=0;
            const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
            if(!ParseGlVersion(version,major,minor)||major<4||(major==4&&minor<3))return false;
            if(!load(getProc))return false;
            attempted=false;
        }
        if(!program&&!attempted) {attempted=true;program=compile();}
        if(!program)return false;
        const auto inputs=ParticleFlowInputs(particles);
        glGetIntegerv(0x8B8D,&previousProgram);glGetIntegerv(0x90D3,&previousBuffer);
        getIntegeri(0x90D3,0,&previousBindings[0]);getIntegeri(0x90D3,1,&previousBindings[1]);
        if(!buffers[0])genBuffers(2,buffers.data());
        if(!buffers[0]||!buffers[1])return false;
        bindBuffer(0x90D2,buffers[0]);
        bufferData(0x90D2,std::ptrdiff_t(inputs.size()*sizeof(CParticleFlowInput)),inputs.data(),0x88E0);
        bindBuffer(0x90D2,buffers[1]);bufferData(0x90D2,std::ptrdiff_t(inputs.size()*sizeof(float)*4),nullptr,0x88E0);
        GLint bytes=0;getBufferParameter(0x90D2,0x8764,&bytes);
        if(bytes!=GLint(inputs.size()*sizeof(float)*4)) {bindBuffer(0x90D2,GLuint(previousBuffer));return false;}
        bindBufferBase(0x90D2,0,buffers[0]);bindBufferBase(0x90D2,1,buffers[1]);
        useProgram(program);
        uniform4f(getUniformLocation(program,"windTime"),wind.x,wind.y,wind.z,seconds);
        uniform1ui(getUniformLocation(program,"particleCount"),GLuint(inputs.size()));
        dispatchCompute(GLuint((inputs.size()+63)/64),1,1);
        memoryBarrier(0x2000);
        useProgram(GLuint(previousProgram));bindBuffer(0x90D2,GLuint(previousBuffer));
        active=true;
        return true;
#endif
    }

    void end() {
        if(!active)return;
        bindBufferBase(0x90D2,0,GLuint(previousBindings[0]));
        bindBufferBase(0x90D2,1,GLuint(previousBindings[1]));
        bindBuffer(0x90D2,GLuint(previousBuffer));active=false;
    }
    GLuint output()const{return active?buffers[1]:0;}
    void release(const void* context) {
        if(context&&context==owner) {
            end();
            if(program&&deleteProgram)deleteProgram(program);
            if(buffers[0]&&deleteBuffers)deleteBuffers(2,buffers.data());
        }
        owner=nullptr;program=0;buffers={};active=attempted=false;
    }

private:
    const void* owner=nullptr;
    GLuint program=0;
    std::array<GLuint,2> buffers{};
    GLint previousProgram=0,previousBuffer=0;
    std::array<GLint,2> previousBindings{};
    bool active=false,attempted=false;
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
    void (APIENTRY* deleteProgram)(GLuint)=nullptr;
    void (APIENTRY* useProgram)(GLuint)=nullptr;
    GLint (APIENTRY* getUniformLocation)(GLuint,const char*)=nullptr;
    void (APIENTRY* uniform4f)(GLint,GLfloat,GLfloat,GLfloat,GLfloat)=nullptr;
    void (APIENTRY* uniform1ui)(GLint,GLuint)=nullptr;
    void (APIENTRY* genBuffers)(GLsizei,GLuint*)=nullptr;
    void (APIENTRY* deleteBuffers)(GLsizei,const GLuint*)=nullptr;
    void (APIENTRY* bindBuffer)(GLenum,GLuint)=nullptr;
    void (APIENTRY* bufferData)(GLenum,std::ptrdiff_t,const void*,GLenum)=nullptr;
    void (APIENTRY* bindBufferBase)(GLenum,GLuint,GLuint)=nullptr;
    void (APIENTRY* getIntegeri)(GLenum,GLuint,GLint*)=nullptr;
    void (APIENTRY* getBufferParameter)(GLenum,GLenum,GLint*)=nullptr;
    void (APIENTRY* dispatchCompute)(GLuint,GLuint,GLuint)=nullptr;
    void (APIENTRY* memoryBarrier)(GLbitfield)=nullptr;

    template<class GetProc>
    bool load(GetProc getProc) {
#define REVCS_FLOW_PROC(member,name) member=reinterpret_cast<decltype(member)>(getProc(name));if(!member)return false;
        REVCS_FLOW_PROC(createShader,"glCreateShader");
        REVCS_FLOW_PROC(shaderSource,"glShaderSource");
        REVCS_FLOW_PROC(compileShader,"glCompileShader");
        REVCS_FLOW_PROC(getShaderiv,"glGetShaderiv");
        REVCS_FLOW_PROC(getShaderInfoLog,"glGetShaderInfoLog");
        REVCS_FLOW_PROC(deleteShader,"glDeleteShader");
        REVCS_FLOW_PROC(createProgram,"glCreateProgram");
        REVCS_FLOW_PROC(attachShader,"glAttachShader");
        REVCS_FLOW_PROC(linkProgram,"glLinkProgram");
        REVCS_FLOW_PROC(getProgramiv,"glGetProgramiv");
        REVCS_FLOW_PROC(deleteProgram,"glDeleteProgram");
        REVCS_FLOW_PROC(useProgram,"glUseProgram");
        REVCS_FLOW_PROC(getUniformLocation,"glGetUniformLocation");
        REVCS_FLOW_PROC(uniform4f,"glUniform4f");
        REVCS_FLOW_PROC(uniform1ui,"glUniform1ui");
        REVCS_FLOW_PROC(genBuffers,"glGenBuffers");
        REVCS_FLOW_PROC(deleteBuffers,"glDeleteBuffers");
        REVCS_FLOW_PROC(bindBuffer,"glBindBuffer");
        REVCS_FLOW_PROC(bufferData,"glBufferData");
        REVCS_FLOW_PROC(bindBufferBase,"glBindBufferBase");
        REVCS_FLOW_PROC(getIntegeri,"glGetIntegeri_v");
        REVCS_FLOW_PROC(getBufferParameter,"glGetBufferParameteriv");
        REVCS_FLOW_PROC(dispatchCompute,"glDispatchCompute");
        REVCS_FLOW_PROC(memoryBarrier,"glMemoryBarrier");
#undef REVCS_FLOW_PROC
        return true;
    }
    GLuint compile() {
        GLuint shader=createShader(0x91B9);
        const char* source=ParticleComputeSource;
        shaderSource(shader,1,&source,nullptr);compileShader(shader);
        GLint ready=0;getShaderiv(shader,0x8B81,&ready);
        if(!ready) {
            char message[2048]{};getShaderInfoLog(shader,sizeof(message),nullptr,message);
            diagnostic=message;deleteShader(shader);return 0;
        }
        GLuint result=createProgram();attachShader(result,shader);linkProgram(result);deleteShader(shader);
        getProgramiv(result,0x8B82,&ready);
        if(!ready){deleteProgram(result);return 0;}
        return result;
    }
};
