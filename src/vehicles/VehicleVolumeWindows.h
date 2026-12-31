// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/renderer/AeroVehicleVolumeBudget.h"
#include "src/renderer/AeroVehicleLamps.h"
#include "src/renderer/Directx11VolumeAPI.h"
#include "src/shaders/AeroPortable.h"

#ifndef GL_PIXEL_UNPACK_BUFFER
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#endif
#ifndef GL_PIXEL_UNPACK_BUFFER_BINDING
#define GL_PIXEL_UNPACK_BUFFER_BINDING 0x88EF
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_DEPTH32F_STENCIL8
#define GL_DEPTH32F_STENCIL8 0x8CAD
#define GL_DEPTH_COMPONENT32F 0x8CAC
#define GL_FLOAT_32_UNSIGNED_INT_24_8_REV 0x8DAD
#endif
#ifndef GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE
#define GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE 0x8211
#endif
#ifndef GL_DEPTH_COMPONENT32
#define GL_DEPTH_COMPONENT32 0x81A7
#endif
#ifndef GL_SAMPLE_BUFFERS
#define GL_SAMPLE_BUFFERS 0x80A8
#endif

using VolumeGenRenderbuffers=void (APIENTRY*)(GLsizei,GLuint*);
using VolumeBindRenderbuffer=void (APIENTRY*)(GLenum,GLuint);
using VolumeRenderbufferStorage=void (APIENTRY*)(GLenum,GLenum,GLsizei,GLsizei);
using VolumeFramebufferRenderbuffer=void (APIENTRY*)(GLenum,GLenum,GLenum,GLuint);
using VolumeDeleteRenderbuffers=void (APIENTRY*)(GLsizei,const GLuint*);
using VolumeBindBuffer=void (APIENTRY*)(GLenum,GLuint);
using VolumeUniform3fv=void (APIENTRY*)(GLint,GLsizei,const GLfloat*);
using VolumeUniformMatrix4fv=void (APIENTRY*)(GLint,GLsizei,GLboolean,const GLfloat*);
static VolumeGenRenderbuffers volumeGenRenderbuffers=nullptr;
static VolumeBindRenderbuffer volumeBindRenderbuffer=nullptr;
static VolumeRenderbufferStorage volumeRenderbufferStorage=nullptr;
static VolumeFramebufferRenderbuffer volumeFramebufferRenderbuffer=nullptr;
static VolumeDeleteRenderbuffers volumeDeleteRenderbuffers=nullptr;
static VolumeBindBuffer volumeBindBuffer=nullptr;
static VolumeUniform3fv volumeUniform3fv=nullptr;
static VolumeUniformMatrix4fv volumeUniformMatrix4fv=nullptr;

static bool inverseMatrix(const float* input,float* output) {return aeroInverse(input,output);}
static void multiplyMatrices(const float* first,const float* second,float* output) {
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row) {
        float value=0;
        for(unsigned index=0;index<4;++index)value+=first[index*4+row]*second[column*4+index];
        output[column*4+row]=value;
    }
}
static void lookAt(const CVector& eye,const CVector& target,CVector up) {
    const auto normal=[](CVector point) {
        const float length=std::hypot(point.x,point.y,point.z);
        return length>0.00001f?CVector{point.x/length,point.y/length,point.z/length}:
            CVector{0,1,0};
    };
    const auto cross=[](const CVector& a,const CVector& b) {
        return CVector{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    };
    const auto forward=normal({target.x-eye.x,target.y-eye.y,target.z-eye.z});
    auto right=cross(forward,up);
    if(std::hypot(right.x,right.y,right.z)<0.00001f)right=cross(forward,{0,1,0});
    right=normal(right);up=cross(right,forward);
    const float matrix[]={right.x,up.x,-forward.x,0,right.y,up.y,-forward.y,0,
        right.z,up.z,-forward.z,0,0,0,0,1};
    glMultMatrixf(matrix);glTranslatef(-eye.x,-eye.y,-eye.z);
}

#define glActiveTexture pglActiveTexture
#define glCreateShader pglCreateShader
#define glShaderSource pglShaderSource
#define glCompileShader pglCompileShader
#define glGetShaderiv pglGetShaderiv
#define glDeleteShader pglDeleteShader
#define glCreateProgram pglCreateProgram
#define glAttachShader pglAttachShader
#define glLinkProgram pglLinkProgram
#define glGetProgramiv pglGetProgramiv
#define glDeleteProgram pglDeleteProgram
#define glUseProgram pglUseProgram
#define glGetUniformLocation pglGetUniformLocation
#define glUniform1i pglUniform1i
#define glUniform1f pglUniform1f
#define glUniform3fv volumeUniform3fv
#define glUniformMatrix4fv volumeUniformMatrix4fv
#define glGenFramebuffers aeroGenFramebuffers
#define glBlitFramebuffer aeroBlit
#define glBindFramebuffer aeroBindFramebuffer
#define glFramebufferTexture2D aeroFramebufferTexture2D
#define glCheckFramebufferStatus aeroCheckFramebufferStatus
#define glDeleteFramebuffers aeroDeleteFramebuffers
#define glGenRenderbuffers volumeGenRenderbuffers
#define glBindRenderbuffer volumeBindRenderbuffer
#define glRenderbufferStorage volumeRenderbufferStorage
#define glFramebufferRenderbuffer volumeFramebufferRenderbuffer
#define glDeleteRenderbuffers volumeDeleteRenderbuffers
#define glBindBuffer volumeBindBuffer
#include "src/renderer/AeroVehicleVolumeGL.h"
#include "src/renderer/AeroLocalVolumeGL.h"
#include "src/renderer/AeroClusteredGL.h"
#undef glBindBuffer
#undef glDeleteRenderbuffers
#undef glFramebufferRenderbuffer
#undef glRenderbufferStorage
#undef glBindRenderbuffer
#undef glGenRenderbuffers
#undef glDeleteFramebuffers
#undef glCheckFramebufferStatus
#undef glFramebufferTexture2D
#undef glBindFramebuffer
#undef glBlitFramebuffer
#undef glGenFramebuffers
#undef glUniformMatrix4fv
#undef glUniform3fv
#undef glUniform1f
#undef glUniform1i
#undef glGetUniformLocation
#undef glUseProgram
#undef glDeleteProgram
#undef glGetProgramiv
#undef glLinkProgram
#undef glAttachShader
#undef glCreateProgram
#undef glDeleteShader
#undef glGetShaderiv
#undef glCompileShader
#undef glShaderSource
#undef glCreateShader
#undef glActiveTexture

static CAeroVehicleVolumeGl gVehicleVolumes;
static CAeroLocalVolumeGl gLocalVolumes;
static CAeroLocalVolumeSelection gFroxelSources;
static CAeroClusteredGl gClusteredLights;
static std::vector<CAeroClusterLight> gClusterSources;
static const std::vector<CAeroClusterLight>& AeroShadowClusterLights() {
    return gClusterSources;
}
static CAeroVehicleVolumeBudget gVehicleVolumeBudget;
static CAeroVehicleLampSet gAeroNearestShadowLamps;
static GLuint gVolumeDepth=0,gVolumeShadowProgram=0;
static HGLRC gVolumeContext=nullptr;
static int gVolumeWidth=0,gVolumeHeight=0;
static GLint gVolumeDepthFormat=0;

static void releaseVcsVehicleVolumes() {
    const HGLRC context=wglGetCurrentContext();
    UltraClusterBuffer.release(context);
    UltraTemporalGl.release(context);
    gVehicleVolumes.release(context);
    gLocalVolumes.release(context);
    gClusteredLights.release(context);
    if(context&&context==gVolumeContext) {
        if(gVolumeDepth)glDeleteTextures(1,&gVolumeDepth);
        if(gVolumeShadowProgram&&pglDeleteProgram)pglDeleteProgram(gVolumeShadowProgram);
    }
    gVolumeDepth=gVolumeShadowProgram=0;
    gVolumeWidth=gVolumeHeight=gVolumeDepthFormat=0;gVolumeContext=nullptr;
}

static bool prepareVcsVehicleVolumeResources(int width,int height,bool requireShadowProgram=false) {
    const HGLRC context=wglGetCurrentContext();
    if(!context||width<=0||height<=0||(gAeroQuality!=4&&uint64_t(width)*height>4194304u))return false;
    GLint maximumTexture=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximumTexture);
    if(width>maximumTexture||height>maximumTexture)return false;
    if(context!=gVolumeContext) {
        releaseVcsVehicleVolumes();gVolumeContext=context;
    }
    if(!loadStoriesShaderFunctions()||!pglActiveTexture||!pglClientActiveTexture||!aeroGenFramebuffers||
       !aeroBindFramebuffer||!aeroFramebufferTexture2D||!aeroCheckFramebufferStatus||!aeroDeleteFramebuffers)return false;
    if(!volumeGenRenderbuffers||!volumeBindRenderbuffer||!volumeRenderbufferStorage||
       !volumeFramebufferRenderbuffer||!volumeDeleteRenderbuffers||!volumeBindBuffer||
       !volumeUniform3fv||!volumeUniformMatrix4fv) {
        volumeGenRenderbuffers=reinterpret_cast<VolumeGenRenderbuffers>(getOpenGlProcAddress("glGenRenderbuffers"));
        volumeBindRenderbuffer=reinterpret_cast<VolumeBindRenderbuffer>(getOpenGlProcAddress("glBindRenderbuffer"));
        volumeRenderbufferStorage=reinterpret_cast<VolumeRenderbufferStorage>(getOpenGlProcAddress("glRenderbufferStorage"));
        volumeFramebufferRenderbuffer=reinterpret_cast<VolumeFramebufferRenderbuffer>(getOpenGlProcAddress("glFramebufferRenderbuffer"));
        volumeDeleteRenderbuffers=reinterpret_cast<VolumeDeleteRenderbuffers>(getOpenGlProcAddress("glDeleteRenderbuffers"));
        volumeBindBuffer=reinterpret_cast<VolumeBindBuffer>(getOpenGlProcAddress("glBindBuffer"));
        volumeUniform3fv=reinterpret_cast<VolumeUniform3fv>(getOpenGlProcAddress("glUniform3fv"));
        volumeUniformMatrix4fv=reinterpret_cast<VolumeUniformMatrix4fv>(getOpenGlProcAddress("glUniformMatrix4fv"));
    }
    if(!volumeGenRenderbuffers||!volumeBindRenderbuffer||!volumeRenderbufferStorage||
       !volumeFramebufferRenderbuffer||!volumeDeleteRenderbuffers||!volumeBindBuffer||
       !volumeUniform3fv||!volumeUniformMatrix4fv)return false;
    GLint sampleBuffers=0;glGetIntegerv(GL_SAMPLE_BUFFERS,&sampleBuffers);
    if(sampleBuffers>0&&!aeroBlit)
        aeroBlit=reinterpret_cast<AeroBlitProc>(getOpenGlProcAddress("glBlitFramebuffer"));
    if(sampleBuffers>0&&!aeroBlit)return false;
    if(requireShadowProgram&&!gVolumeShadowProgram) {
        std::string error;
        const GLuint vertex=compileStoriesShader(GL_VERTEX_SHADER,PortableShadowVertex,error);
        const GLuint fragment=compileStoriesShader(GL_FRAGMENT_SHADER,PortableShadowFragment,error);
        if(!vertex||!fragment) {if(vertex)pglDeleteShader(vertex);if(fragment)pglDeleteShader(fragment);return false;}
        gVolumeShadowProgram=pglCreateProgram();
        pglAttachShader(gVolumeShadowProgram,vertex);pglAttachShader(gVolumeShadowProgram,fragment);
        pglLinkProgram(gVolumeShadowProgram);pglDeleteShader(vertex);pglDeleteShader(fragment);
        GLint linked=0;pglGetProgramiv(gVolumeShadowProgram,GL_LINK_STATUS,&linked);
        if(!linked){pglDeleteProgram(gVolumeShadowProgram);gVolumeShadowProgram=0;return false;}
    }
    if(!gVolumeDepth)glGenTextures(1,&gVolumeDepth);
    if(!gVolumeDepth)return false;
    GLint depthBits=0,stencilBits=0;
    glGetIntegerv(GL_DEPTH_BITS,&depthBits);
    glGetIntegerv(GL_STENCIL_BITS,&stencilBits);
    if(!depthBits)return false;
    // # Depth blits must match the draw attachment, including packed stencil and the difference between integer D32 and floating-point D32F.
    bool floatingDepth=stencilBits&&depthBits>24;
    if(depthBits>24&&!stencilBits) {
        using AttachmentParameter=void (APIENTRY*)(GLenum,GLenum,GLenum,GLint*);
        const auto getParameter=reinterpret_cast<AttachmentParameter>(getOpenGlProcAddress("glGetFramebufferAttachmentParameteriv"));
        if(getParameter) {
            GLint drawTarget=0,componentType=0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawTarget);
            getParameter(GL_DRAW_FRAMEBUFFER,drawTarget?GL_DEPTH_ATTACHMENT:GL_DEPTH,
                GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE,&componentType);
            floatingDepth=componentType==GL_FLOAT;
        }
    }
    const GLint internalFormat=stencilBits?(floatingDepth?GL_DEPTH32F_STENCIL8:GL_DEPTH24_STENCIL8):
        depthBits<=16?GL_DEPTH_COMPONENT16:depthBits<=24?GL_DEPTH_COMPONENT24:
        floatingDepth?GL_DEPTH_COMPONENT32F:GL_DEPTH_COMPONENT32;
    const GLenum sourceType=stencilBits?(floatingDepth?GL_FLOAT_32_UNSIGNED_INT_24_8_REV:GL_UNSIGNED_INT_24_8):
        floatingDepth?GL_FLOAT:GL_UNSIGNED_INT;
    if(width!=gVolumeWidth||height!=gVolumeHeight||internalFormat!=gVolumeDepthFormat) {
        GLint active=0,bound=0,unpack=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        pglActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);volumeBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glBindTexture(GL_TEXTURE_2D,gVolumeDepth);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,internalFormat,width,height,0,stencilBits?GL_DEPTH_STENCIL:GL_DEPTH_COMPONENT,
            sourceType,nullptr);
        GLint allocatedWidth=0,allocatedHeight=0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&allocatedWidth);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&allocatedHeight);
        volumeBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(unpack));glBindTexture(GL_TEXTURE_2D,GLuint(bound));
        pglActiveTexture(GLenum(active));
        if(allocatedWidth!=width||allocatedHeight!=height)return false;
        gVolumeWidth=width;gVolumeHeight=height;gVolumeDepthFormat=internalFormat;
    }
    return true;
}

static bool drawVcsVehicleVolumes(const std::vector<const CArchiveBrowser*>& browsers,
    const CWorldDetailPlan* details,const std::vector<uint8_t>* selected,
    const CC2dWorldLightState& frameLightState,const CAeroVehicleLampSet& set) {
    const unsigned lampCount=set.frontCount;
    if(!lampCount)return false;
    GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
    if(!prepareVcsVehicleVolumeResources(viewport[2],viewport[3],true))return false;
    GLfloat projection[16]{},view[16]{};glGetFloatv(GL_PROJECTION_MATRIX,projection);glGetFloatv(GL_MODELVIEW_MATRIX,view);
    stopStoriesShaderProgram();
    return gVehicleVolumes.draw(set.lamps,lampCount,gVolumeDepth,viewport[2],viewport[3],projection,view,
        wglGetCurrentContext(),[&](const double*,const double*) {
            pglUseProgram(gVolumeShadowProgram);
            pglUniform1i(pglGetUniformLocation(gVolumeShadowProgram,"tex0"),0);
            const GLint textureFlag=pglGetUniformLocation(gVolumeShadowProgram,"uUseTexture");
            pglActiveTexture(GL_TEXTURE0);pglClientActiveTexture(GL_TEXTURE0);
            drawAeroWorldCasters(browsers,details,selected,textureFlag,&frameLightState);
        },gAeroQuality==4);
}

static void drawVcsLocalVolumes(const CAeroLocalVolumeSelection& sources) {
    if(!gAeroEnabled||gAeroQuality<3||VcsDx::active()||
       !gActive||!gPlayerCameraEnabled||gUnderwaterFrame.immersion>.535f||
       !sources.count)return;
    GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
    if(!prepareVcsVehicleVolumeResources(viewport[2],viewport[3]))return;
    GLfloat projection[16]{},view[16]{};glGetFloatv(GL_PROJECTION_MATRIX,projection);glGetFloatv(GL_MODELVIEW_MATRIX,view);
    stopStoriesShaderProgram();
    gLocalVolumes.draw(sources.lights,sources.count,
        gVolumeDepth,viewport[2],viewport[3],projection,view,wglGetCurrentContext(),gAeroQuality==4);
}

static void drawVcsWorldLightVolumes(const std::vector<const CArchiveBrowser*>& browsers,
    const CWorldDetailPlan* details,const std::vector<uint8_t>* selected,const CVector& eye,
    const CC2dWorldLightState& lightState) {
    if(VcsDx::directGameplayRendering())return;
    if((!DrawFlags.effects&&!DrawFlags.vehicles)||!gAeroEnabled||gAeroQuality<3||
        !gActive||!gPlayerCameraEnabled||
        gUnderwaterFrame.immersion>.535f)return;
    const bool dx11=VcsDx11::active();
    const bool ultraHigh=gAeroQuality==4;
    if(VcsDx::active()&&(!dx11||!ultraHigh))return;
    auto sources=gFroxelSources;
    if(DrawFlags.vehicles&&gNativeVehiclesEnabled) {
        const auto& nearest=gAeroNearestShadowLamps;
        const bool drawn=!dx11&&drawVcsVehicleVolumes(browsers,details,selected,lightState,nearest);
        if(ultraHigh)SubmitAeroVehicleLamps(sources,nearest,{eye.x,eye.y,eye.z},drawn);
    }
    if(ultraHigh)sources.limitInterior(!UltraFrame.outdoors,
        gCutsceneActive||gMissionEnvironment.cutscene.playing||
        (gMissionEnvironment.cutscene.finished&&gNativeCutscene.scene().ready()));
    std::array<float,3> shafts{};
    if(dx11&&ultraHigh&&DrawFlags.effects&&UltraFrame.outdoors&&
        !UltraFrame.underwater&&gUnderwaterFrame.immersion<=0&&
        gStoriesSky.isEnabled()&&gAeroShadowReady&&gAeroCascades.valid&&
        gPrelightViewMode!=ePrelightViewMode::Raw) {
        const bool moon=gAeroNightLight.active;
        shafts=AeroShaftColor(gStoriesSky.state(),moon,moon?gAeroMoonVisibility:gAeroSunVisibility);
    }
    if(!sources.count&&std::max({shafts[0],shafts[1],shafts[2]})<=.001f)return;
    if(dx11) {
        GLfloat projection[16],view[16];
        glGetFloatv(GL_PROJECTION_MATRIX,projection);
        glGetFloatv(GL_MODELVIEW_MATRIX,view);
        VcsDx11::drawAeroVolumes(sources.lights.data(),sources.count,projection,view,shafts);
    } else {
        drawVcsLocalVolumes(sources);
    }
}

static void drawVcsClusteredLights() {
    if(UltraClusterBuffer.available())return;
    if(!gAeroEnabled||gAeroQuality!=4||VcsDx::active()||
        !gActive||gClusterSources.empty())return;
    GLint viewport[4]{};glGetIntegerv(GL_VIEWPORT,viewport);
    if(!prepareVcsVehicleVolumeResources(viewport[2],viewport[3]))return;
    GLfloat projection[16]{},view[16]{};
    glGetFloatv(GL_PROJECTION_MATRIX,projection);glGetFloatv(GL_MODELVIEW_MATRIX,view);
    gClusteredLights.draw(gClusterSources,view,projection,wglGetCurrentContext());
}
