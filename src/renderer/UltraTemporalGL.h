// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/shaders/ShaderText.h"

#include "UltraTemporal.h"
#include "CompatShaderGL.h"
#include "GLVersion.h"
#include <cstddef>
#include <cstring>
#include <string>

#ifndef APIENTRY
#define APIENTRY
#endif

class CUltraTemporalGl {
public:
    template<class GetProc>
    bool begin(int& width,int& height,const void* context,GetProc getProc,float budgetMilliseconds=16.667f,
        bool dynamicResolution=false) {
        if(active&&context==owner)reset(context);
        active=false;lastFrameRendered=false;UltraTemporalRecording=false;
        if(!context) {diagnostic="Ultra [High] is waiting for an OpenGL context.";return false;}
        if(width<16||height<16) {diagnostic="Ultra [High] is waiting for a usable viewport.";return false;}
        if(context!=owner) {
            owner=context;clearNames();
            if(!load(getProc))return false;
        }
        if(!postProgram||!motionProgram)return false;
        outputWidth=width;outputHeight=height;
        updateResolution(std::clamp(budgetMilliseconds,8.0f,33.334f),dynamicResolution);
        const int requestedWidth=std::max(16,int(std::round(float(width)*resolutionScale)));
        const int requestedHeight=std::max(16,int(std::round(float(height)*resolutionScale)));
        glGetIntegerv(0x8CA6,&destinationDraw);glGetIntegerv(0x8CAA,&destinationRead);
        glGetIntegerv(0x8825,&destinationBuffer);
        if(!allocateScene(requestedWidth,requestedHeight))return false;
        bindFramebuffer(0x8D40,sceneFramebuffer);
        setDrawBuffer(0x8CE0);glReadBuffer(0x8CE0);
        width=sceneWidth;height=sceneHeight;
        active=true;cameraReady=false;
        if(queryCounter) {
            const unsigned slot=unsigned(frameSerial%querySlots);
            if(!queryPending[slot]) {queryCounter(queries[slot*2],0x8E28);queryStarted=true;}
        }
        return true;
    }

    bool setCamera(const float* view,const float* projection,double seconds,const void* scene) {
        if(!active)return false;
        glGetIntegerv(GL_VIEWPORT,viewRectangle.data());
        if(!UltraTemporalCamera.advance(view,projection,viewRectangle[2],viewRectangle[3],seconds,scene))return false;
        UltraTemporalObjects.begin(UltraTemporalCamera.frame,UltraTemporalCamera.history);
        UltraTemporalRecording=true;cameraReady=true;
        GLint mode=GL_MODELVIEW;glGetIntegerv(GL_MATRIX_MODE,&mode);
        glMatrixMode(GL_PROJECTION);glLoadMatrixf(UltraTemporalCamera.projection.data());
        glMatrixMode(GLenum(mode));
        return true;
    }

    bool finish(const CUltraFrame& frame) {
        if(!active)return false;
        UltraTemporalRecording=false;
        if(!cameraReady) {
            diagnostic="Ultra [High] has an HDR frame but no game camera.";
            restoreRaw();finishTimer();return false;
        }
        const int width=viewRectangle[2],height=viewRectangle[3];
        const int finalWidth=std::max(1,int(std::round(double(width)*outputWidth/sceneWidth)));
        const int finalHeight=std::max(1,int(std::round(double(height)*outputHeight/sceneHeight)));
        GLint oldProgram=0,oldActive=0,oldMatrixMode=0;
        glGetIntegerv(0x8B8D,&oldProgram);glGetIntegerv(0x84E0,&oldActive);glGetIntegerv(GL_MATRIX_MODE,&oldMatrixMode);
        glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        const PixelUnpackState pixelUnpack;
        GLint oldArray=0,oldElements=0,oldUnpack=0;
        glGetIntegerv(0x8894,&oldArray);glGetIntegerv(0x8895,&oldElements);glGetIntegerv(0x88EF,&oldUnpack);
        bindBuffer(0x8892,0);bindBuffer(0x8893,0);bindBuffer(0x88EC,0);
        std::array<GLint,8> oldTextures{},oldSamplers{};
        for(unsigned unit=0;unit<oldTextures.size();++unit) {
            functions.activeTexture(0x84C0+unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTextures[unit]);
            if(bindSampler) {glGetIntegerv(0x8919,&oldSamplers[unit]);bindSampler(unit,0);}
        }
        functions.activeTexture(0x84C0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        bool rendered=false;
        if(allocateView(width,height,finalWidth,finalHeight)) {
            glDisable(GL_SCISSOR_TEST);glDisable(GL_ALPHA_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
            glDisable(GL_FOG);glDisable(GL_LIGHTING);glDisable(GL_STENCIL_TEST);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
#ifndef __ANDROID__
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
#endif
            bindFramebuffer(0x8CA8,sceneFramebuffer);bindFramebuffer(0x8CA9,depthFramebuffer);
            blitFramebuffer(viewRectangle[0],viewRectangle[1],viewRectangle[0]+width,viewRectangle[1]+height,
                0,0,width,height,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            drawMotion(frame);
            functions.useProgram(postProgram);
            configure(frame);
            glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
            bindTexture(0,sceneColor);bindTexture(1,depthTexture);bindTexture(2,historyTextures[historyIndex]);
            bindTexture(3,motionTexture);bindTexture(4,metadataTexture);bindTexture(5,depthTexture);
            bindTexture(6,depthTexture);bindTexture(7,exposureTextures[exposureIndex]);
            scalar("uSourceLevel",0);
            pass(hierarchyTexture,0,width,height,0);
            int mipWidth=width,mipHeight=height;
            for(int level=1;level<hierarchyLevels;++level) {
                bindTexture(5,hierarchyTexture);
                functions.activeTexture(0x84C0+5);
                glTexParameteri(GL_TEXTURE_2D,0x813C,0);glTexParameteri(GL_TEXTURE_2D,0x813D,level-1);
                vector2("uInputSize",float(mipWidth),float(mipHeight));scalar("uSourceLevel",float(level-1));
                mipWidth=std::max(1,mipWidth/2);mipHeight=std::max(1,mipHeight/2);
                pass(hierarchyTexture,1,mipWidth,mipHeight,level);
            }
            functions.activeTexture(0x84C0+5);glBindTexture(GL_TEXTURE_2D,hierarchyTexture);
            glTexParameteri(GL_TEXTURE_2D,0x813C,0);glTexParameteri(GL_TEXTURE_2D,0x813D,hierarchyLevels-1);
            vector2("uInputSize",float(width),float(height));
            pass(atmosphereTexture,3,std::max(1,width/2),std::max(1,height/2));
            bindTexture(6,atmosphereTexture);
            pass(workTexture,2,width,height);
            bindTexture(0,workTexture);vector4("uSceneRect",0,0,1,1);
            const int nextHistory=1-historyIndex;
            pass(historyTextures[nextHistory],4,finalWidth,finalHeight);
            bindTexture(0,historyTextures[nextHistory]);
            const int nextExposure=1-exposureIndex;
            pass(exposureTextures[nextExposure],5,1,1);
            bindTexture(7,exposureTextures[nextExposure]);
            for(int level=0;level<3;++level) {
                const int divisor=2<<level;
                if(level)bindTexture(2,bloomTextures[level-1]);
                pass(bloomTextures[level],16+level,(finalWidth+divisor-1)/divisor,(finalHeight+divisor-1)/divisor);
            }
            bindTexture(2,bloomTextures[0]);
            bindTexture(4,bloomTextures[1]);
            bindTexture(6,bloomTextures[2]);
            bindFramebuffer(0x8D40,GLuint(destinationDraw));setDrawBuffer(GLenum(destinationBuffer));
            const int x=int(std::round(double(viewRectangle[0])*outputWidth/sceneWidth));
            const int y=int(std::round(double(viewRectangle[1])*outputHeight/sceneHeight));
            glViewport(x,y,finalWidth,finalHeight);integer("uPass",6);quad();
            historyIndex=nextHistory;exposureIndex=nextExposure;historyReady=true;rendered=true;
        }
        for(unsigned unit=0;unit<oldTextures.size();++unit) {
            functions.activeTexture(0x84C0+unit);glBindTexture(GL_TEXTURE_2D,GLuint(oldTextures[unit]));
            if(bindSampler)bindSampler(unit,GLuint(oldSamplers[unit]));
        }
        bindBuffer(0x8892,GLuint(oldArray));bindBuffer(0x8893,GLuint(oldElements));bindBuffer(0x88EC,GLuint(oldUnpack));
        functions.useProgram(GLuint(oldProgram));functions.activeTexture(GLenum(oldActive));
        bindFramebuffer(0x8D40,sceneFramebuffer);
        glPopClientAttrib();pixelUnpack.restore();glPopAttrib();glMatrixMode(GLenum(oldMatrixMode));
        bindFramebuffer(0x8CA9,GLuint(destinationDraw));bindFramebuffer(0x8CA8,GLuint(destinationRead));
        if(!rendered)restoreRaw();
        else {
            const int x=int(std::round(double(viewRectangle[0])*outputWidth/sceneWidth));
            const int y=int(std::round(double(viewRectangle[1])*outputHeight/sceneHeight));
            glViewport(x,y,finalWidth,finalHeight);
            active=false;
        }
        finishTimer();
        lastFrameRendered=rendered;
        if(rendered)diagnostic="Ultra [High] HDR and temporal frame rendered.";
        return rendered;
    }

    bool running() const {return active;}
    bool lastFrameResolved() const {return lastFrameRendered;}
    float scale() const {return resolutionScale;}
    double gpuMilliseconds() const {return measuredGpuMilliseconds;}
    const std::string& status() const {return diagnostic;}

    void reset(const void* context=nullptr) {
        if(active&&context&&context==owner) {
            bindFramebuffer(0x8CA9,GLuint(destinationDraw));bindFramebuffer(0x8CA8,GLuint(destinationRead));
            setDrawBuffer(GLenum(destinationBuffer));glViewport(0,0,outputWidth,outputHeight);
            active=false;cameraReady=false;UltraTemporalRecording=false;
            finishTimer();
        }
        historyReady=false;lastFrameRendered=false;
        UltraTemporalCamera.reset();UltraTemporalObjects.reset();
    }
    void release(const void* context) {
        if(context!=owner) {clearNames();owner=nullptr;reset();return;}
        reset(context);
        std::array<GLuint,12> textures{sceneColor,sceneDepth,depthTexture,motionTexture,metadataTexture,
            motionDepth,workTexture,atmosphereTexture,historyTextures[0],historyTextures[1],
            exposureTextures[0],exposureTextures[1]};
        glDeleteTextures(GLsizei(bloomTextures.size()),bloomTextures.data());
        glDeleteTextures(GLsizei(textures.size()),textures.data());glDeleteTextures(1,&hierarchyTexture);
        const GLuint framebuffers[]{sceneFramebuffer,postFramebuffer,depthFramebuffer,motionFramebuffer};
        if(deleteFramebuffers)deleteFramebuffers(4,framebuffers);
        if(functions.deleteProgram) {if(postProgram)functions.deleteProgram(postProgram);if(motionProgram)functions.deleteProgram(motionProgram);}
        if(deleteQueries&&queries[0])deleteQueries(querySlots*2,queries.data());
        clearNames();owner=nullptr;reset();
    }

private:
    struct PixelUnpackState {
        std::array<GLint,4> values{};
        static constexpr std::array<GLenum,4> names{
            GL_UNPACK_ALIGNMENT,GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS};
        PixelUnpackState() {for(size_t index=0;index<names.size();++index)glGetIntegerv(names[index],&values[index]);}
        void restore() const {for(size_t index=0;index<names.size();++index)glPixelStorei(names[index],values[index]);}
    };
    void setDrawBuffer(GLenum attachment) {drawBuffers(1,&attachment);}
    static bool hasExtension(const char* name) {
        const char* extensions=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if(!extensions)return false;
        const size_t length=std::strlen(name);
        for(const char* match=std::strstr(extensions,name);match;match=std::strstr(match+length,name))
            if((match==extensions||match[-1]==' ')&&(match[length]==' '||match[length]=='\0'))return true;
        return false;
    }
    using BindFramebuffer=void(APIENTRY*)(GLenum,GLuint);
    using GenFramebuffers=void(APIENTRY*)(GLsizei,GLuint*);
    using DeleteFramebuffers=void(APIENTRY*)(GLsizei,const GLuint*);
    using FramebufferTexture=void(APIENTRY*)(GLenum,GLenum,GLenum,GLuint,GLint);
    using CheckFramebuffer=GLenum(APIENTRY*)(GLenum);
    using BlitFramebuffer=void(APIENTRY*)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
    using DrawBuffers=void(APIENTRY*)(GLsizei,const GLenum*);
    using BindBuffer=void(APIENTRY*)(GLenum,GLuint);
    using BindSampler=void(APIENTRY*)(GLuint,GLuint);
    using Uniform1=void(APIENTRY*)(GLint,GLfloat);
    using Uniform2=void(APIENTRY*)(GLint,GLfloat,GLfloat);
    using Uniform4=void(APIENTRY*)(GLint,GLfloat,GLfloat,GLfloat,GLfloat);
    using UniformMatrix=void(APIENTRY*)(GLint,GLsizei,GLboolean,const GLfloat*);
    using ClientActiveTexture=void(APIENTRY*)(GLenum);
    using QueryCounter=void(APIENTRY*)(GLuint,GLenum);
    using GetQuery=void(APIENTRY*)(GLuint,GLenum,GLuint*);
    using GetQuery64=void(APIENTRY*)(GLuint,GLenum,uint64_t*);
    BindFramebuffer bindFramebuffer=nullptr;
    GenFramebuffers genFramebuffers=nullptr,genQueries=nullptr;
    DeleteFramebuffers deleteFramebuffers=nullptr,deleteQueries=nullptr;
    FramebufferTexture framebufferTexture=nullptr;
    CheckFramebuffer checkFramebuffer=nullptr;
    BlitFramebuffer blitFramebuffer=nullptr;
    DrawBuffers drawBuffers=nullptr;
    BindBuffer bindBuffer=nullptr;
    BindSampler bindSampler=nullptr;
    Uniform1 uniform1=nullptr;
    Uniform2 uniform2=nullptr;
    Uniform4 uniform4=nullptr;
    UniformMatrix uniformMatrix=nullptr;
    ClientActiveTexture clientActiveTexture=nullptr;
    QueryCounter queryCounter=nullptr;
    GetQuery getQuery=nullptr;
    GetQuery64 getQuery64=nullptr;
    CCompatGlFunctions functions;
    const void* owner=nullptr;
    GLuint postProgram=0,motionProgram=0,sceneFramebuffer=0,postFramebuffer=0,depthFramebuffer=0,motionFramebuffer=0;
    GLuint sceneColor=0,sceneDepth=0,depthTexture=0,motionTexture=0,metadataTexture=0,motionDepth=0;
    GLuint workTexture=0,atmosphereTexture=0,hierarchyTexture=0;
    std::array<GLuint,2> historyTextures{},exposureTextures{};
    std::array<GLuint,3> bloomTextures{};
    int sceneWidth=0,sceneHeight=0,viewWidth=0,viewHeight=0,historyWidth=0,historyHeight=0;
    int outputWidth=0,outputHeight=0,historyIndex=0,exposureIndex=0,hierarchyLevels=0;
    GLint destinationDraw=0,destinationRead=0,destinationBuffer=GL_BACK;
    std::array<GLint,4> viewRectangle{};
    static constexpr unsigned querySlots=4;
    std::array<GLuint,querySlots*2> queries{};
    std::array<bool,querySlots> queryPending{};
    uint64_t frameSerial=0,lastScaleFrame=0;
    float resolutionScale=1;
    double measuredGpuMilliseconds=0;
    bool active=false,cameraReady=false,historyReady=false,queryStarted=false,disjointTimer=false;
    bool lastFrameRendered=false;
    std::string diagnostic;

    void clearNames() {
        postProgram=motionProgram=sceneFramebuffer=postFramebuffer=depthFramebuffer=motionFramebuffer=0;
        sceneColor=sceneDepth=depthTexture=motionTexture=metadataTexture=motionDepth=workTexture=atmosphereTexture=hierarchyTexture=0;
        historyTextures={};exposureTextures={};bloomTextures={};queries={};queryPending={};
        sceneWidth=sceneHeight=viewWidth=viewHeight=historyWidth=historyHeight=0;
        active=false;historyReady=false;cameraReady=false;queryStarted=false;lastFrameRendered=false;
    }
    template<class GetProc>
    bool load(GetProc getProc) {
        functions=CompatGlFunctions();
        bindFramebuffer=reinterpret_cast<BindFramebuffer>(getProc("glBindFramebuffer"));
        genFramebuffers=reinterpret_cast<GenFramebuffers>(getProc("glGenFramebuffers"));
        deleteFramebuffers=reinterpret_cast<DeleteFramebuffers>(getProc("glDeleteFramebuffers"));
        framebufferTexture=reinterpret_cast<FramebufferTexture>(getProc("glFramebufferTexture2D"));
        checkFramebuffer=reinterpret_cast<CheckFramebuffer>(getProc("glCheckFramebufferStatus"));
        blitFramebuffer=reinterpret_cast<BlitFramebuffer>(getProc("glBlitFramebuffer"));
        drawBuffers=reinterpret_cast<DrawBuffers>(getProc("glDrawBuffers"));
        bindBuffer=reinterpret_cast<BindBuffer>(getProc("glBindBuffer"));
        bindSampler=reinterpret_cast<BindSampler>(getProc("glBindSampler"));
        uniform1=reinterpret_cast<Uniform1>(getProc("glUniform1f"));
        uniform2=reinterpret_cast<Uniform2>(getProc("glUniform2f"));
        uniform4=reinterpret_cast<Uniform4>(getProc("glUniform4f"));
        uniformMatrix=reinterpret_cast<UniformMatrix>(getProc("glUniformMatrix4fv"));
#ifdef __ANDROID__
        clientActiveTexture=glClientActiveTexture;
#else
        clientActiveTexture=reinterpret_cast<ClientActiveTexture>(getProc("glClientActiveTexture"));
#endif
        if(!functions.valid()||!functions.activeTexture||!functions.uniform3||!bindFramebuffer||!genFramebuffers||
            !deleteFramebuffers||!framebufferTexture||!checkFramebuffer||!blitFramebuffer||!drawBuffers||!bindBuffer||
            !uniform1||!uniform2||!uniform4||!uniformMatrix||!clientActiveTexture) {
            diagnostic="Ultra [High] temporal rendering requires framebuffer and floating-point texture support.";return false;
        }
        const std::string vertex=VcsShaderText({
#include "revcs_aero_temporal_vert_literal.inc"
        });
        const std::string fragment=VcsShaderText({
#include "revcs_aero_temporal_frag_literal.inc"
        });
        const std::string motionVertex=VcsShaderText({
#include "revcs_aero_motion_vert_literal.inc"
        });
        const std::string motionFragment=VcsShaderText({
#include "revcs_aero_motion_frag_literal.inc"
        });
        std::string shaderDiagnostic;
        postProgram=LinkCompatProgram(functions,vertex.c_str(),fragment.c_str(),&shaderDiagnostic);
        if(!postProgram) {diagnostic="Ultra [High] temporal program: "+shaderDiagnostic;return false;}
        motionProgram=LinkCompatProgram(functions,motionVertex.c_str(),motionFragment.c_str(),&shaderDiagnostic);
        if(!motionProgram) {diagnostic="Ultra [High] motion program: "+shaderDiagnostic;return false;}
        queryCounter=nullptr;disjointTimer=false;
#ifdef __ANDROID__
        if(hasExtension("GL_EXT_disjoint_timer_query")) {
            genQueries=reinterpret_cast<GenFramebuffers>(getProc("glGenQueriesEXT"));
            deleteQueries=reinterpret_cast<DeleteFramebuffers>(getProc("glDeleteQueriesEXT"));
            queryCounter=reinterpret_cast<QueryCounter>(getProc("glQueryCounterEXT"));
            getQuery=reinterpret_cast<GetQuery>(getProc("glGetQueryObjectuivEXT"));
            getQuery64=reinterpret_cast<GetQuery64>(getProc("glGetQueryObjectui64vEXT"));
            using GetQueryParameter=void(APIENTRY*)(GLenum,GLenum,GLint*);
            const auto getQueryParameter=reinterpret_cast<GetQueryParameter>(getProc("glGetQueryivEXT"));
            GLint counterBits=0;
            if(getQueryParameter)getQueryParameter(0x8E28,0x8864,&counterBits);
            if(counterBits<=0)queryCounter=nullptr;
            disjointTimer=queryCounter!=nullptr;
        }
#else
        genQueries=reinterpret_cast<GenFramebuffers>(getProc("glGenQueries"));
        deleteQueries=reinterpret_cast<DeleteFramebuffers>(getProc("glDeleteQueries"));
        queryCounter=reinterpret_cast<QueryCounter>(getProc("glQueryCounter"));
        getQuery=reinterpret_cast<GetQuery>(getProc("glGetQueryObjectuiv"));
        getQuery64=reinterpret_cast<GetQuery64>(getProc("glGetQueryObjectui64v"));
        int major=0,minor=0;
        const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const bool coreTimer=ParseGlVersion(version,major,minor)&&(major>3||(major==3&&minor>=3));
        if(!coreTimer&&!hasExtension("GL_ARB_timer_query"))queryCounter=nullptr;
#endif
        if(genQueries&&deleteQueries&&queryCounter&&getQuery&&getQuery64)genQueries(querySlots*2,queries.data());
        else queryCounter=nullptr;
        diagnostic="Ultra [High] temporal rendering ready";return true;
    }
    void texture(GLuint& name,int width,int height,GLint format,GLenum external=GL_RGBA,
        GLenum type=GL_FLOAT,bool linear=true,int level=0) {
        if(!name)glGenTextures(1,&name);
        glBindTexture(GL_TEXTURE_2D,name);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,linear?GL_LINEAR:GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,linear?GL_LINEAR:GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        glTexImage2D(GL_TEXTURE_2D,level,format,width,height,0,external,type,nullptr);
    }
    bool allocateScene(int width,int height) {
        GLint previousActive=0,previousTexture=0,previousUnpack=0;
        glGetIntegerv(0x84E0,&previousActive);functions.activeTexture(0x84C0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousTexture);glGetIntegerv(0x88EF,&previousUnpack);
        const PixelUnpackState pixelUnpack;bindBuffer(0x88EC,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        if(!sceneFramebuffer)genFramebuffers(1,&sceneFramebuffer);
        if(width!=sceneWidth||height!=sceneHeight||!sceneColor||!sceneDepth) {
            texture(sceneColor,width,height,0x881A);
            texture(sceneDepth,width,height,0x88F0,0x84F9,0x84FA,false);
        }
        bindFramebuffer(0x8D40,sceneFramebuffer);
        framebufferTexture(0x8D40,0x8CE0,GL_TEXTURE_2D,sceneColor,0);
        framebufferTexture(0x8D40,0x821A,GL_TEXTURE_2D,sceneDepth,0);
        setDrawBuffer(0x8CE0);glReadBuffer(0x8CE0);
        const bool complete=checkFramebuffer(0x8D40)==0x8CD5;
        bindFramebuffer(0x8CA9,GLuint(destinationDraw));bindFramebuffer(0x8CA8,GLuint(destinationRead));
        glBindTexture(GL_TEXTURE_2D,GLuint(previousTexture));bindBuffer(0x88EC,GLuint(previousUnpack));
        functions.activeTexture(GLenum(previousActive));pixelUnpack.restore();
        if(!complete) {diagnostic="The graphics device could not create the Ultra [High] HDR frame.";return false;}
        sceneWidth=width;sceneHeight=height;return true;
    }
    bool allocateView(int width,int height,int finalWidth,int finalHeight) {
        functions.activeTexture(0x84C0);
        if(!postFramebuffer)genFramebuffers(1,&postFramebuffer);
        if(!depthFramebuffer)genFramebuffers(1,&depthFramebuffer);
        if(!motionFramebuffer)genFramebuffers(1,&motionFramebuffer);
        if(viewWidth!=width||viewHeight!=height||!depthTexture) {
            texture(depthTexture,width,height,0x88F0,0x84F9,0x84FA,false);
            texture(motionDepth,width,height,0x81A6,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,false);
            texture(motionTexture,width,height,0x8814,GL_RGBA,GL_FLOAT,false);
            texture(metadataTexture,width,height,0x881A,GL_RGBA,GL_FLOAT,false);
            texture(workTexture,width,height,0x881A);
            texture(atmosphereTexture,std::max(1,width/2),std::max(1,height/2),0x881A);
            hierarchyLevels=1;
            for(int w=width,h=height;;) {
                texture(hierarchyTexture,w,h,0x8230,0x8227,GL_FLOAT,false,hierarchyLevels-1);
                if(w==1&&h==1)break;
                w=std::max(1,w/2);h=std::max(1,h/2);++hierarchyLevels;
            }
            glTexParameteri(GL_TEXTURE_2D,0x813C,0);glTexParameteri(GL_TEXTURE_2D,0x813D,hierarchyLevels-1);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,0x2700);
            viewWidth=width;viewHeight=height;
        }
        if(historyWidth!=finalWidth||historyHeight!=finalHeight||!historyTextures[0]) {
            for(auto& name:historyTextures)texture(name,finalWidth,finalHeight,0x881A);
            for(int level=0;level<3;++level) {
                const int divisor=2<<level;
                texture(bloomTextures[level],(finalWidth+divisor-1)/divisor,(finalHeight+divisor-1)/divisor,0x881A);
            }
            historyWidth=finalWidth;historyHeight=finalHeight;historyReady=false;
        }
        if(!exposureTextures[0])for(auto& name:exposureTextures)texture(name,1,1,0x881A);
        bindFramebuffer(0x8D40,depthFramebuffer);
        framebufferTexture(0x8D40,0x821A,GL_TEXTURE_2D,depthTexture,0);
        setDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);
        if(checkFramebuffer(0x8D40)!=0x8CD5) {
            diagnostic="The graphics device could not create the Ultra [High] depth frame.";return false;
        }
        bindFramebuffer(0x8D40,motionFramebuffer);
        framebufferTexture(0x8D40,0x8CE0,GL_TEXTURE_2D,motionTexture,0);
        framebufferTexture(0x8D40,0x8CE1,GL_TEXTURE_2D,metadataTexture,0);
        framebufferTexture(0x8D40,0x8D00,GL_TEXTURE_2D,motionDepth,0);
        const GLenum attachments[]{0x8CE0,0x8CE1};drawBuffers(2,attachments);
        if(checkFramebuffer(0x8D40)!=0x8CD5) {
            diagnostic="The graphics device could not create the Ultra [High] actor motion frame.";return false;
        }
        bindFramebuffer(0x8D40,postFramebuffer);
        framebufferTexture(0x8D40,0x8CE0,GL_TEXTURE_2D,workTexture,0);
        setDrawBuffer(0x8CE0);glReadBuffer(0x8CE0);
        if(checkFramebuffer(0x8D40)!=0x8CD5) {
            diagnostic="The graphics device could not create the Ultra [High] post-processing frame.";return false;
        }
        return true;
    }
    void drawMotion(const CUltraFrame& frame) {
        bindFramebuffer(0x8D40,motionFramebuffer);
        const GLenum attachments[]{0x8CE0,0x8CE1};drawBuffers(2,attachments);
        glViewport(0,0,viewWidth,viewHeight);glClearColor(0,0,0,-1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
        functions.useProgram(motionProgram);
        functions.uniformInteger(functions.getUniform(motionProgram,"uDiffuse"),0);
        uniform1(functions.getUniform(motionProgram,"uWorldPerEye"),frame.worldPerEye);
        struct MotionVertex {
            std::array<float,3> position;
            std::array<float,2> uv;
            std::array<float,4> previous;
            std::array<float,4> color;
        };
        std::vector<MotionVertex> vertices;
        glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        for(const auto& object:UltraTemporalObjects.draws()) {
            vertices.clear();vertices.reserve(object.vertices.size());
            for(const auto& vertex:object.vertices)
                vertices.push_back({vertex.current,vertex.uv,
                    {vertex.previous[0],vertex.previous[1],vertex.previous[2],vertex.previousValid},
                    {vertex.previousValid,1,1,vertex.alpha}});
            if(vertices.empty())continue;
            const char* data=reinterpret_cast<const char*>(vertices.data());
            glVertexPointer(3,GL_FLOAT,sizeof(MotionVertex),data+offsetof(MotionVertex,position));
            glColorPointer(4,GL_FLOAT,sizeof(MotionVertex),data+offsetof(MotionVertex,color));
            clientActiveTexture(0x84C0);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2,GL_FLOAT,sizeof(MotionVertex),data+offsetof(MotionVertex,uv));
            glNormalPointer(GL_FLOAT,sizeof(MotionVertex),data+offsetof(MotionVertex,previous));
            uniformMatrix(functions.getUniform(motionProgram,"uCurrentClip"),1,GL_FALSE,object.currentClip.data());
            uniformMatrix(functions.getUniform(motionProgram,"uPreviousClip"),1,GL_FALSE,object.previousClip.data());
            uniformMatrix(functions.getUniform(motionProgram,"uModelView"),1,GL_FALSE,object.modelView.data());
            uniformMatrix(functions.getUniform(motionProgram,"uPreviousModelView"),1,GL_FALSE,object.previousModelView.data());
            for(const auto& batch:object.batches) {
                functions.activeTexture(0x84C0);glBindTexture(GL_TEXTURE_2D,batch.texture);
                functions.uniformInteger(functions.getUniform(motionProgram,"uTextured"),batch.texture?1:0);
                functions.uniformInteger(functions.getUniform(motionProgram,"uMaterial"),batch.material);
                uniform1(functions.getUniform(motionProgram,"uAlphaReference"),batch.alphaReference);
                if(batch.count%3==0)glDrawArrays(GL_TRIANGLES,GLint(batch.first),GLsizei(batch.count));
            }
        }
        glDisableClientState(GL_NORMAL_ARRAY);
        clientActiveTexture(0x84C0);glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);glDisableClientState(GL_COLOR_ARRAY);
    }
    void configure(const CUltraFrame& frame) {
        const auto& camera=UltraTemporalCamera;
        const char* samplers[]{"uScene","uDepth","uHistory","uMotion","uMetadata","uHierarchy","uAtmosphere","uExposure"};
        for(int unit=0;unit<8;++unit)integer(samplers[unit],unit);
        matrix("uProjection",camera.projection);matrix("uInverseProjection",camera.inverseProjection);
        matrix("uInverseViewProjection",camera.inverseViewProjection);matrix("uPreviousViewProjection",camera.previousViewProjection);
        matrix("uView",camera.view);matrix("uPreviousView",camera.previousView);matrix("uPreviousProjection",camera.previousProjection);
        vector3("uCamera",frame.camera);vector3("uSunDirection",frame.sunDirection);vector3("uMoonDirection",frame.moonDirection);
        vector3("uSunColor",frame.sunColor);vector3("uMoonColor",frame.moonColor);
        vector3("uHorizon",frame.horizon);vector3("uZenith",frame.zenith);
        vector4("uWeather",frame.weather[0],frame.weather[1],frame.weather[2],frame.weather[3]);
        vector2("uFog",frame.fog[0],frame.fog[1]);scalar("uWorldPerEye",frame.worldPerEye);
        scalar("uElapsed",std::clamp(frame.elapsed,0.0f,.25f));scalar("uFocusDistance",frame.focusDistance);
        vector2("uJitterDelta",camera.jitterDelta[0],camera.jitterDelta[1]);
        vector2("uCurrentJitter",camera.jitterUv[0],camera.jitterUv[1]);
        vector2("uInputSize",float(viewWidth),float(viewHeight));vector2("uOutputSize",float(historyWidth),float(historyHeight));
        vector4("uSceneRect",float(viewRectangle[0])/sceneWidth,float(viewRectangle[1])/sceneHeight,
            float(viewWidth)/sceneWidth,float(viewHeight)/sceneHeight);
        integer("uHistoryValid",historyReady&&camera.history?1:0);
        integer("uOutdoors",frame.outdoors?1:0);integer("uUnderwater",frame.underwater?1:0);integer("uCutscene",frame.cutscene?1:0);
    }
    void pass(GLuint target,int mode,int width,int height,int level=0) {
        bindFramebuffer(0x8D40,postFramebuffer);
        framebufferTexture(0x8D40,0x8CE0,GL_TEXTURE_2D,target,level);
        setDrawBuffer(0x8CE0);glViewport(0,0,width,height);integer("uPass",mode);quad();
    }
    void bindTexture(unsigned unit,GLuint textureName) {
        functions.activeTexture(0x84C0+unit);glBindTexture(GL_TEXTURE_2D,textureName);
    }
    void integer(const char* name,int value) {functions.uniformInteger(functions.getUniform(postProgram,name),value);}
    void scalar(const char* name,float value) {uniform1(functions.getUniform(postProgram,name),value);}
    void vector2(const char* name,float x,float y) {uniform2(functions.getUniform(postProgram,name),x,y);}
    void vector3(const char* name,const std::array<float,3>& value) {
        functions.uniform3(functions.getUniform(postProgram,name),value[0],value[1],value[2]);
    }
    void vector4(const char* name,float x,float y,float z,float w) {uniform4(functions.getUniform(postProgram,name),x,y,z,w);}
    void matrix(const char* name,const TemporalMatrix& value) {
        uniformMatrix(functions.getUniform(postProgram,name),1,GL_FALSE,value.data());
    }
    void quad() {
        functions.activeTexture(0x84C0);
        glBegin(GL_TRIANGLE_STRIP);
        glTexCoord2f(0,0);glVertex2f(-1,-1);glTexCoord2f(1,0);glVertex2f(1,-1);
        glTexCoord2f(0,1);glVertex2f(-1,1);glTexCoord2f(1,1);glVertex2f(1,1);
        glEnd();
    }
    void finishTimer() {
        if(queryStarted&&queryCounter) {
            const unsigned slot=unsigned(frameSerial%querySlots);
            queryCounter(queries[slot*2+1],0x8E28);queryPending[slot]=true;queryStarted=false;
        }
        ++frameSerial;
    }
    void updateResolution(float budget,bool enabled) {
        if(!enabled)resolutionScale=1.0f;
        if(!queryCounter)return;
        if(disjointTimer) {
            GLboolean disjoint=GL_FALSE;glGetBooleanv(0x8FBB,&disjoint);
            if(disjoint) {queryPending={};measuredGpuMilliseconds=0;return;}
        }
        for(unsigned slot=0;slot<querySlots;++slot)if(queryPending[slot]) {
            GLuint available=0;getQuery(queries[slot*2+1],0x8867,&available);
            if(!available)continue;
            uint64_t start=0,end=0;getQuery64(queries[slot*2],0x8866,&start);getQuery64(queries[slot*2+1],0x8866,&end);
            queryPending[slot]=false;
            const double elapsed=double(end-start)*.000001;
            if(end<start||elapsed<=0||elapsed>1000)continue;
            measuredGpuMilliseconds=measuredGpuMilliseconds>0?measuredGpuMilliseconds*.9+elapsed*.1:elapsed;
        }
        if(!enabled||frameSerial<lastScaleFrame+30||measuredGpuMilliseconds<=0)return;
        float next=resolutionScale;
        if(measuredGpuMilliseconds>budget*1.12)next-=.0625f;
        else if(measuredGpuMilliseconds<budget*.72)next+=.03125f;
        next=std::clamp(next,.6875f,1.0f);
        if(next!=resolutionScale) {resolutionScale=next;lastScaleFrame=frameSerial;}
    }
    void restoreRaw() {
        GLint previousProgram=0,previousMode=0,previousActive=0;
        glGetIntegerv(0x8B8D,&previousProgram);glGetIntegerv(GL_MATRIX_MODE,&previousMode);glGetIntegerv(0x84E0,&previousActive);
        bindFramebuffer(0x8CA9,GLuint(destinationDraw));bindFramebuffer(0x8CA8,GLuint(destinationRead));
        setDrawBuffer(GLenum(destinationBuffer));
        glPushAttrib(GL_ALL_ATTRIB_BITS);functions.useProgram(0);functions.activeTexture(0x84C0);
        glViewport(0,0,outputWidth,outputHeight);glDisable(GL_DEPTH_TEST);glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_LIGHTING);glDisable(GL_FOG);
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,sceneColor);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4f(1,1,1,1);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        quad();glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GLenum(previousMode));
        glPopAttrib();functions.useProgram(GLuint(previousProgram));functions.activeTexture(GLenum(previousActive));
        bindFramebuffer(0x8CA8,GLuint(destinationRead));glViewport(0,0,outputWidth,outputHeight);
        active=false;historyReady=false;
    }
};

inline CUltraTemporalGl UltraTemporalGl;
