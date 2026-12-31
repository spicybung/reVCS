// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void* getOpenGlProcAddress(const char* name) {
    void* proc = reinterpret_cast<void*>(wglGetProcAddress(name));
    if (proc == reinterpret_cast<void*>(0x1) || proc == reinterpret_cast<void*>(0x2) || proc == reinterpret_cast<void*>(0x3) || proc == reinterpret_cast<void*>(-1)) {
        proc = nullptr;
    }
    if (!proc) {
        HMODULE module = GetModuleHandleW(L"opengl32.dll");
        if (module) proc = reinterpret_cast<void*>(GetProcAddress(module, name));
    }
    return proc;
}

static bool loadStoriesShaderFunctions() {
    pglCreateShader = reinterpret_cast<PFNGLCREATESHADERPROC>(getOpenGlProcAddress("glCreateShader"));
    pglShaderSource = reinterpret_cast<PFNGLSHADERSOURCEPROC>(getOpenGlProcAddress("glShaderSource"));
    pglCompileShader = reinterpret_cast<PFNGLCOMPILESHADERPROC>(getOpenGlProcAddress("glCompileShader"));
    pglGetShaderiv = reinterpret_cast<PFNGLGETSHADERIVPROC>(getOpenGlProcAddress("glGetShaderiv"));
    pglGetShaderInfoLog = reinterpret_cast<PFNGLGETSHADERINFOLOGPROC>(getOpenGlProcAddress("glGetShaderInfoLog"));
    pglDeleteShader = reinterpret_cast<PFNGLDELETESHADERPROC>(getOpenGlProcAddress("glDeleteShader"));
    pglCreateProgram = reinterpret_cast<PFNGLCREATEPROGRAMPROC>(getOpenGlProcAddress("glCreateProgram"));
    pglAttachShader = reinterpret_cast<PFNGLATTACHSHADERPROC>(getOpenGlProcAddress("glAttachShader"));
    pglLinkProgram = reinterpret_cast<PFNGLLINKPROGRAMPROC>(getOpenGlProcAddress("glLinkProgram"));
    pglGetProgramiv = reinterpret_cast<PFNGLGETPROGRAMIVPROC>(getOpenGlProcAddress("glGetProgramiv"));
    pglGetProgramInfoLog = reinterpret_cast<PFNGLGETPROGRAMINFOLOGPROC>(getOpenGlProcAddress("glGetProgramInfoLog"));
    pglDeleteProgram = reinterpret_cast<PFNGLDELETEPROGRAMPROC>(getOpenGlProcAddress("glDeleteProgram"));
    pglUseProgram = reinterpret_cast<PFNGLUSEPROGRAMPROC>(getOpenGlProcAddress("glUseProgram"));
    pglGetUniformLocation = reinterpret_cast<PFNGLGETUNIFORMLOCATIONPROC>(getOpenGlProcAddress("glGetUniformLocation"));
    pglUniform1i = reinterpret_cast<PFNGLUNIFORM1IPROC>(getOpenGlProcAddress("glUniform1i"));
    pglUniform1f = reinterpret_cast<PFNGLUNIFORM1FPROC>(getOpenGlProcAddress("glUniform1f"));
    pglUniform2f = reinterpret_cast<PFNGLUNIFORM2FPROC>(getOpenGlProcAddress("glUniform2f"));
    pglUniform3f = reinterpret_cast<PFNGLUNIFORM3FPROC>(getOpenGlProcAddress("glUniform3f"));
    pglUniformMatrix4fv=reinterpret_cast<UniformMatrix4fvProc>(getOpenGlProcAddress("glUniformMatrix4fv"));
    pglMultiTexCoord2f = reinterpret_cast<MultiTexCoord2fProc>(getOpenGlProcAddress("glMultiTexCoord2f"));
    pglClientActiveTexture = reinterpret_cast<VcsClientActiveTextureProc>(getOpenGlProcAddress("glClientActiveTexture"));
    pglActiveTexture = reinterpret_cast<PFNGLACTIVETEXTUREPROC>(getOpenGlProcAddress("glActiveTexture"));

    return pglCreateShader && pglShaderSource && pglCompileShader && pglGetShaderiv && pglGetShaderInfoLog &&
           pglDeleteShader && pglCreateProgram && pglAttachShader && pglLinkProgram && pglGetProgramiv &&
           pglGetProgramInfoLog && pglDeleteProgram && pglUseProgram && pglGetUniformLocation && pglUniform1i &&
           pglUniform1f && pglUniform2f && pglUniform3f && pglUniformMatrix4fv;
}

static GLuint compileStoriesShader(GLenum type, const char* source, std::string& error) {
    GLuint shader = pglCreateShader(type);
    if (shader == 0) {
        error = "Could not create the graphics effect.";
        return 0;
    }

    const GLchar* sources[] = { source };
    pglShaderSource(shader, 1, sources, nullptr);
    pglCompileShader(shader);

    GLint ok = 0;
    pglGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        pglGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::string log(size_t(std::max(1, length)), '\0');
        GLsizei written = 0;
        pglGetShaderInfoLog(shader, GLsizei(log.size()), &written, log.data());
        if (written >= 0 && size_t(written) < log.size()) log.resize(size_t(written));
        error = log.empty() ? "Could not prepare the graphics effect." : log;
        pglDeleteShader(shader);
        return 0;
    }

    return shader;
}

#include "src/renderer/Mikk.h"
#include "src/renderer/Subdivision.h"
#include "src/shaders/AeroTessellation.h"
static std::vector<CModelPoint> buildPreviewGouraudNormals(
    const std::vector<CModelPoint>& points,
    const std::vector<CModelTriangle>& triangles
) {
    // # Keep the normals stored in the model. Fill in the missing ones.
    std::vector<CModelPoint> normals(points.size());
    if(std::all_of(points.begin(),points.end(),[](const CModelPoint& point){return point.hasNormal||point.hasEnvironmentNormal;})) {
        for(size_t i=0;i<points.size();++i)normals[i]={points[i].nx,points[i].ny,points[i].nz};
        return normals;
    }
    for (const CModelTriangle& triangle : triangles) {
        if (triangle.a >= points.size() || triangle.b >= points.size() || triangle.c >= points.size()) continue;
        const CModelPoint& a = points[triangle.a];
        const CModelPoint& b = points[triangle.b];
        const CModelPoint& c = points[triangle.c];
        CModelPoint ab{b.x - a.x, b.y - a.y, b.z - a.z};
        CModelPoint ac{c.x - a.x, c.y - a.y, c.z - a.z};
        CModelPoint face = VcsPreview::crossVcsPoint(ab, ac);
        if (!std::isfinite(face.x) || !std::isfinite(face.y) || !std::isfinite(face.z) ||
            VcsPreview::lengthSqVcsPoint(face) <= 0.00000001f) {
            continue;
        }
        for (uint32_t index : {triangle.a, triangle.b, triangle.c}) {
            normals[index].x += face.x;
            normals[index].y += face.y;
            normals[index].z += face.z;
        }
    }
    for (size_t i=0;i<normals.size();i++) {
        if(points[i].hasNormal||points[i].hasEnvironmentNormal)normals[i]={points[i].nx,points[i].ny,points[i].nz};
        else normals[i]=VcsPreview::normalizeVcsPoint(normals[i],CModelPoint{0,0,1});
    }
    return normals;
}
static std::array<float,3> StoriesLightDirection(const CSkyState& sky);
#include "src/renderer/AeroClusterBufferGL.h"
#include "src/renderer/UltraTemporalGL.h"
#include "src/renderer/Aero.h"
#include "src/renderer/AeroDeferred.h"

// # The Windows OpenGL 1.1 headers expose newer entry points through Aero's already-loaded procedure table.
#define glActiveTexture pglActiveTexture
#define glUseProgram pglUseProgram
#define glUniform1i pglUniform1i
#define glGetUniformLocation pglGetUniformLocation
#define glGenFramebuffers aeroGenFramebuffers
#define glBindFramebuffer aeroBindFramebuffer
#define glFramebufferTexture2D aeroFramebufferTexture2D
#define glCheckFramebufferStatus aeroCheckFramebufferStatus
#define glDeleteFramebuffers aeroDeleteFramebuffers
#include "src/renderer/AeroActorShadowGL.h"
#undef glDeleteFramebuffers
#undef glCheckFramebufferStatus
#undef glFramebufferTexture2D
#undef glBindFramebuffer
#undef glGenFramebuffers
#undef glGetUniformLocation
#undef glUniform1i
#undef glUseProgram
#undef glActiveTexture
#include "src/renderer/AeroShadowBudget.h"
#include "src/renderer/ActorShadowPolicy.h"
static CActorShadowPasses gActorShadowPasses;
static CAeroActorShadowGl gAeroActorShadow;
static bool gAeroActorShadowActive=false;
static std::array<float,4> gAeroActorLocalShadowLight{};
static CUltraLowParticleGl gUltraLowParticleProgram;
static void releaseVcsVehicleVolumes();

static void setVcsAeroEnabled(bool enabled) {
    if (gAeroEnabled == enabled) return;
    gAeroEnabled = enabled;
    if (!enabled) {
        gAeroActorShadow.release(wglGetCurrentContext());
        gAeroActorShadowActive=false;
        releaseVcsVehicleVolumes();
        VcsClearSubdivisionCache();
        gAeroReleasePending = true;
        gAeroShadowReady = false;
    }
}

static bool gAeroHasTangents=false;
using AeroTexCoord4Proc=void (APIENTRY*)(GLenum,GLfloat,GLfloat,GLfloat,GLfloat);
static AeroTexCoord4Proc aeroTexCoord4=nullptr;

static bool buildStoriesShaderProgram(eShaderKind kind) {
    if(VcsDx::active()) {
        gStoriesShaderStatus = VcsDx::direct3D11() ? "DirectX 11" : "DirectX 9";
        return true;
    }
    const bool console = gStoriesConsoleProfile == 2 || gStoriesConsoleProfile == 3;
    const size_t profile = console ? size_t(gStoriesConsoleProfile - 2) : 0;
    const size_t index = console ? 16u + profile * 5u + size_t(kind) :
        gNeoEnabled ? (kind == eShaderKind::Vehicle ? 12u : 11u) : gAeroEnabled ? 10u : 5u + size_t(kind);
    auto& slot = gStoriesShaderPrograms[index];
    if(slot.tried) {
        gStoriesShaderProgram=slot.program;gStoriesShaderReady=slot.ready;
        gStoriesShaderStatus=slot.status;
        return slot.ready;
    }
    slot.tried=true;
    gStoriesShaderProgram=0;gStoriesShaderReady=false;
    gStoriesShaderTried = true;
    gStoriesShaderStatus.clear();

    if (!loadStoriesShaderFunctions()) {
        slot.status = gStoriesShaderStatus = "Advanced graphics are unavailable. Basic graphics are being used.";
        return false;
    }

    std::string error;
    const char* vertex = console ? VcsShaderSources::console_vert[profile][size_t(kind)] :
        gNeoEnabled ? VcsShaderSources::neo_vertex :
        gAeroEnabled ? VcsShaderSources::aero_vertex : StoriesVertexShaderSource(true, kind);
    GLuint vertexShader = compileStoriesShader(GL_VERTEX_SHADER, vertex, error);
    if (vertexShader == 0) {
        slot.status = gStoriesShaderStatus = "vertex shader: " + error;
        return false;
    }

    const char* fragment = console ? VcsShaderSources::console_frag[profile][size_t(kind)] :
        gNeoEnabled ? VcsShaderSources::neo_world :
        gAeroEnabled ? VcsShaderSources::aero_fragment : StoriesFragmentShaderSource(true, kind);
    GLuint fragmentShader = compileStoriesShader(GL_FRAGMENT_SHADER, fragment, error);
    if (fragmentShader == 0) {
        pglDeleteShader(vertexShader);
        slot.status = gStoriesShaderStatus = "fragment shader: " + error;
        return false;
    }

    GLuint program = pglCreateProgram();
    if(!program) {
        pglDeleteShader(vertexShader);pglDeleteShader(fragmentShader);
        slot.status=gStoriesShaderStatus="OpenGL could not create the surface shader program.";
        return false;
    }
    pglAttachShader(program, vertexShader);
    pglAttachShader(program, fragmentShader);
    pglLinkProgram(program);
    pglDeleteShader(vertexShader);
    pglDeleteShader(fragmentShader);

    GLint linked = 0;
    pglGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        GLint length = 0;
        pglGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(size_t(std::max(1, length)), '\0');
        GLsizei written = 0;
        pglGetProgramInfoLog(program, GLsizei(log.size()), &written, log.data());
        if (written >= 0 && size_t(written) < log.size()) log.resize(size_t(written));
        pglDeleteProgram(program);
        slot.status = gStoriesShaderStatus = log.empty() ? "shader link failed" : log;
        return false;
    }

    gStoriesShaderProgram = program;
    slot.program=program;slot.ready=true;
    gStoriesShaderReady = true;
    slot.status = gStoriesShaderStatus = "OpenGL surface shader program ready.";
    return true;
}

// # Aero - Tessellation
static bool buildAeroTessellationProgram() {
    auto& slot = gStoriesShaderPrograms[40];
    if (slot.tried) return slot.ready;
    slot.tried = true;
    if (!loadStoriesShaderFunctions()) {
        slot.status="OpenGL shader functions are unavailable.";
        return false;
    }
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (!version || version[0] < '4' || version[0] > '9' || version[1] != '.') {
        slot.status="World and actor tessellation require OpenGL 4.0 or newer.";
        return false;
    }
    pglPatchParameteri = reinterpret_cast<PatchParameteriProc>(getOpenGlProcAddress("glPatchParameteri"));
    if (!pglPatchParameteri) {
        slot.status="OpenGL did not provide glPatchParameteri for tessellation.";
        return false;
    }

    std::string fragment = VcsShaderSources::aero_fragment;
    const auto versionEnd = fragment.find('\n');
    if (fragment.compare(0, 12, "#version 120") != 0 || versionEnd == std::string::npos) {
        slot.status="The embedded Aero fragment shader has an unexpected version declaration.";
        return false;
    }
    fragment.replace(0, versionEnd, "#version 400 compatibility");
    size_t offset = 0;
    while ((offset = fragment.find("varying ", offset)) != std::string::npos) {
        fragment.replace(offset, 8, "in ");
        offset += 3;
    }
    std::string error;
    const GLenum types[] = { GL_VERTEX_SHADER, GLenum(0x8E88), GLenum(0x8E87), GL_FRAGMENT_SHADER };
    const char* stages[] = { "vertex", "tessellation control", "tessellation evaluation", "fragment" };
    const char* sources[] = { VcsAeroTessellation::vertex, VcsAeroTessellation::control,
        VcsAeroTessellation::evaluation, fragment.c_str() };
    GLuint shaders[4] = {};
    for (size_t i = 0; i < 4; ++i) {
        shaders[i] = compileStoriesShader(types[i], sources[i], error);
        if (!shaders[i]) {
            for (GLuint shader : shaders) if (shader) pglDeleteShader(shader);
            slot.status=std::string("Aero ")+stages[i]+" shader: "+error;
            return false;
        }
    }
    const GLuint program = pglCreateProgram();
    if (!program) {
        for (GLuint shader : shaders) pglDeleteShader(shader);
        slot.status="OpenGL could not create the Aero tessellation program.";
        return false;
    }
    for (GLuint shader : shaders) pglAttachShader(program, shader);
    pglLinkProgram(program);
    for (GLuint shader : shaders) pglDeleteShader(shader);
    GLint linked = 0;
    pglGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        GLint length=0;
        pglGetProgramiv(program,GL_INFO_LOG_LENGTH,&length);
        std::string log(size_t(std::max(1,length)),'\0');
        GLsizei written=0;
        pglGetProgramInfoLog(program,GLsizei(log.size()),&written,log.data());
        if(written>=0&&size_t(written)<log.size())log.resize(size_t(written));
        slot.status="Aero tessellation link: "+(log.empty()?std::string("no driver diagnostic was returned"):log);
        pglDeleteProgram(program);
        return false;
    }
    slot.program = program;
    slot.ready = true;
    slot.status="OpenGL world and actor tessellation program ready.";
    return true;
}

static bool AeroTessellationEnabled() {
    return !VcsDx::active() && gOpenGlRenderMode == eOpenGlRenderMode::Stories &&
        gAeroEnabled && gAeroQuality == 4 && gStoriesConsoleProfile < 0 && !gNeoEnabled &&
        buildAeroTessellationProgram();
}

static void stopStoriesShaderProgram() {
    gAeroTessellationActive = false;
    if(VcsDx::active()) {VcsDx::endSurface();return;}
    releaseAeroForwardReflections();
    if (pglUseProgram) pglUseProgram(0);
    if(aeroDeferredActive)glDrawBuffer(GL_COLOR_ATTACHMENT0);
}

static void bindVcsCtwLighting(GLuint program,const CCtwEnvironment& environment,
    const GLfloat* view,float fogStart,float fogEnd,float alphaCutoff,bool textured,bool orthographic) {
    const auto location=[&](const char* name){return pglGetUniformLocation(program,name);};
    const auto colour=[&](const char* name,CCtwColour value) {
        pglUniform3f(location(name),value.r,value.g,value.b);
    };
    colour("ambientColour",environment.ambient);
    colour("sunColour",environment.sun);
    colour("specularColour",environment.nativePsp?environment.specular:environment.sun);
    colour("fogColour",environment.fog);
    colour("sunEye",{
        view[0]*environment.sunX+view[4]*environment.sunY+view[8]*environment.sunZ,
        view[1]*environment.sunX+view[5]*environment.sunY+view[9]*environment.sunZ,
        view[2]*environment.sunX+view[6]*environment.sunY+view[10]*environment.sunZ});
    colour("upEye",{view[8],view[9],view[10]});
    pglUniform1i(location("diffuseTexture"),0);
    pglUniform1i(location("uUseTexture"),textured);
    pglUniform1i(location("orthographicView"),orthographic);
    pglUniform1i(location("nativeFog"),environment.nativePsp);
    pglUniform1f(location("alphaCutoff"),alphaCutoff);
    pglUniform1f(location("fogStart"),fogStart);
    pglUniform1f(location("fogEnd"),fogEnd);
    pglUniform1f(location("fogAmount"),environment.fogAmount);
    pglUniform1f(location("lightning"),environment.lightning);
    pglUniform1f(location("wetness"),gCtwWetSurfaces?environment.wetness:0);
    pglUniform1f(location("specularStrength"),gCtwSpecularStrength);
    pglUniform1f(location("roughness"),gCtwRoughness);
}

static void bindAeroEmission(const std::string& name,float strength) {
    if((!gAeroEnabled)||!gStoriesShaderProgram||!pglGetUniformLocation)return;
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uEmissiveStrength"),
        std::clamp(strength,0.0f,1.1f));
}

template<class Image>
static void bindAeroEmission(const std::string& name,const Image& rgba) {
    bindAeroEmission(name,AeroMaterialEmission(name,rgba));
}

static void bindVcsPspTextureUniforms(bool textured) {
    if(gStoriesConsoleProfile!=3||VcsDx::active()||!gStoriesShaderProgram||
        !pglGetUniformLocation||!pglUniform1f||!pglUniform2f)return;
    GLint width=0,height=0,maximumLevel=0;
    if(textured) {
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        GLint filter=GL_LINEAR;
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&filter);
        if(filter>=GL_NEAREST_MIPMAP_NEAREST&&filter<=GL_LINEAR_MIPMAP_LINEAR) {
            glGetTexParameteriv(GL_TEXTURE_2D,TextureMaxLevel,&maximumLevel);
            int completeLevels=0;
            for(int span=std::max(width,height);span>1;span/=2)++completeLevels;
            maximumLevel=std::clamp(maximumLevel,0,completeLevels);
        }
    }
    pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureSize"),float(width),float(height));
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspMaxMipLevel"),float(maximumLevel));
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureLodBias"),0);
}

static void bindVcsPspEnvironmentUniforms(GLuint texture) {
    if(gStoriesConsoleProfile!=3||VcsDx::active()||!gStoriesShaderProgram||
        !pglActiveTexture||!pglGetUniformLocation||!pglUniform2f)return;
    GLint width=0,height=0;
    if(texture) {
        pglActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,texture);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        pglActiveTexture(GL_TEXTURE0);
    }
    pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uPspEnvironmentSize"),float(width),float(height));
}

static void bindVcsPspModelState(bool prelit,int lodMode,float lodSlope,float depthOffset=0.0f) {
    if(gStoriesConsoleProfile!=3)return;
    if(VcsDx::active()) {
        VcsDx::setPspPrelitModel(prelit);
        VcsDx::setPspStripState(lodMode,lodSlope,depthOffset);
    } else if(gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform1i&&pglUniform1f) {
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPspPrelitModel"),prelit?1:0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureLodMode"),lodMode);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureLodSlope"),lodSlope);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspDepthOffset"),depthOffset);
    }
}

static std::array<float,3> StoriesLightDirection(const CSkyState& sky) {
    const auto& mission=gMissionEnvironment;
    if(gStoriesConsoleProfile==3&&gStoriesSky.extraColourInterpolation()>0.0f)
        return gActive&&mission.extraLightDirectionSet?
            PspExtraLightDirection(mission.extraLightDirection):PspExtraLightDirection();
    return {sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
}

static void bindVcsPspLocalLights(const std::array<float,3>* entityPosition=nullptr) {
    if(gStoriesConsoleProfile!=3)return;
    GLfloat modelView[16];
    glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
    const auto position=entityPosition?*entityPosition:PspEntityPosition(gStoriesView,modelView);
    const auto overrideDirection=StoriesLightDirection(gStoriesSky.state());
    const auto lights=PspSelectLocalLights(gPspPointLights,position,gStoriesSky.state().spriteBrightness,
        gStoriesSky.extraColourInterpolation()>0.0f?&overrideDirection:nullptr);
    const char* directionNames[]{"uPspExtraLightEye0","uPspExtraLightEye1"};
    const char* colorNames[]{"uPspExtraLightColor0","uPspExtraLightColor1"};
    for(size_t index=0;index<lights.lights.size();++index) {
        const auto& light=lights.lights[index];
        std::array<float,3> eyeDirection{};
        for(size_t axis=0;axis<3;++axis)
            eyeDirection[axis]=gStoriesView[axis]*light.direction[0]+
                gStoriesView[4+axis]*light.direction[1]+gStoriesView[8+axis]*light.direction[2];
        if(VcsDx::active())
            VcsDx::setPspLocalLight(unsigned(index),eyeDirection.data(),light.color.data());
        else if(gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform3f) {
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,directionNames[index]),
                eyeDirection[0],eyeDirection[1],eyeDirection[2]);
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,colorNames[index]),
                light.color[0],light.color[1],light.color[2]);
        }
    }
}

static float PspCameraLodFactor() {
    GLfloat projection[16];
    glGetFloatv(GL_PROJECTION_MATRIX,projection);
    return PspTextureCameraFactor(projection[0]);
}

static void bindVcsPspWorldStrip(const CWorldMesh& mesh,uint32_t stripIndex,bool nativeScenery,
    float cameraFactor) {
    if(gStoriesConsoleProfile!=3)return;
    const auto* strip=stripIndex<mesh.pspStrips.size()?&mesh.pspStrips[stripIndex]:nullptr;
    float slope=1.0f;
    if(strip) {
        slope=PspWorldTextureLodSlope(strip->textureLodSlope);
        if(strip->modelSlope) {
            GLint width=0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            slope=PspModelTextureLodSlope(strip->textureLodSlope,float(width),cameraFactor);
        }
    }
    bindVcsPspModelState(nativeScenery&&!mesh.nativeHasNormals,strip?2:0,slope,
        strip&&strip->depthCenterOffset?-4.0f/65535.0f:0.0f);
    if(nativeScenery&&mesh.nativeHasNormals)bindVcsPspLocalLights();
    if(strip&&strip->cullBackFaces) {glEnable(GL_CULL_FACE);glCullFace(GL_BACK);}
    else glDisable(GL_CULL_FACE);
}

static bool DebugAlphaDisabled() {
    return DebugRender.enabled&&DebugRender.alphaChanged&&!DebugRender.alphaTest;
}

static void ApplyDebugCulling() {
    if(DebugRender.backfaceCulling) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
    } else glDisable(GL_CULL_FACE);
}

static void StoriesAlphaFunction(float threshold,unsigned pspReference=8u) {
    glAlphaFunc(gStoriesConsoleProfile==3?GL_GEQUAL:GL_GREATER,
        gStoriesConsoleProfile==3?float(std::min(pspReference,255u))/255.0f:threshold);
}

static void bindVcsPs2Material(float intensity,bool prelit=false) {
    if(gStoriesConsoleProfile!=2)return;
    const auto game=ePs2LightingGame::ViceCityStories;
    const float frameIntensity=1.0f;
    const float coefficient=float(Ps2EnvironmentCoefficient(intensity,frameIntensity,game));
    if(VcsDx::active()) {
        VcsDx::setPs2PrelitModel(prelit);
        VcsDx::setPs2EnvironmentCoefficient(coefficient);
    } else if(gStoriesShaderProgram&&pglUniform1f&&pglUniform1i) {
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2PrelitModel"),prelit?1:0);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2EnvironmentCoefficient"),coefficient);
    }
}

static void bindVcsPs2LocalLights(const std::array<float,3>* entityPosition=nullptr,
    bool worldView=false,uint8_t alpha=255) {
    if(gStoriesConsoleProfile!=2)return;
    GLfloat modelView[16];
    glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
    const auto position=entityPosition?*entityPosition:Ps2EntityPosition(gStoriesView,modelView);
    const auto lights=Ps2SelectLocalLights(gPs2PointLights,position);
    const char* directionNames[]{"uPs2ExtraLightEye0","uPs2ExtraLightEye1","uPs2ExtraLightEye2"};
    const char* colorNames[]{"uPs2ExtraLightColor0","uPs2ExtraLightColor1","uPs2ExtraLightColor2"};
    for(size_t index=0;index<lights.colors.size();++index) {
        const auto direction=Ps2EyeDirection(gStoriesView,lights.directions[index]);
        const auto color=Ps2LocalLightBytes(lights.colors[index]);
        if(VcsDx::active())VcsDx::setPs2LocalLight(unsigned(index),direction.data(),color.data());
        else if(gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform3f) {
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,directionNames[index]),
                direction[0],direction[1],direction[2]);
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,colorNames[index]),
                color[0],color[1],color[2]);
        }
    }
    const auto& sky=gStoriesSky.state();
    const auto selected=Ps2SelectLighting(
        {sky.ambient.r,sky.ambient.g,sky.ambient.b},
        {sky.ambientBlur.r,sky.ambientBlur.g,sky.ambientBlur.b},
        {sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b},
        {sky.objectAmbientBlur.r,sky.objectAmbientBlur.g,sky.objectAmbientBlur.b},
        {sky.directional.r,sky.directional.g,sky.directional.b});
    auto lighting=Ps2EntityLighting(ePs2LightingGame::ViceCityStories,
        {sky.ambient.r,sky.ambient.g,sky.ambient.b},selected,lights.ambientMultiplier);
    lighting.world.multiplier[3]=float(alpha)*Ps2FloatConstant(0x3B808081u);
    if(VcsDx::active()) {
        const auto fog=Ps2FogParameters(worldView?
            sky.worldFogStart:sky.previewFogStart,worldView?
            sky.worldFarClip:sky.previewFarClip);
        VcsDx::setPs2Lighting(lighting,fog);
    } else if(gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform3f) {
        using Uniform4=void (APIENTRY*)(GLint,GLfloat,GLfloat,GLfloat,GLfloat);
        const auto uniform4=reinterpret_cast<Uniform4>(getOpenGlProcAddress("glUniform4f"));
        if(uniform4)uniform4(pglGetUniformLocation(gStoriesShaderProgram,"uPs2WorldMultiplier"),
            lighting.world.multiplier[0],lighting.world.multiplier[1],lighting.world.multiplier[2],
            lighting.world.multiplier[3]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2ActorAmbient"),
            lighting.actorAmbient[0],lighting.actorAmbient[1],lighting.actorAmbient[2]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2DirectionalColor"),
            lighting.actorDirectional[0],lighting.actorDirectional[1],lighting.actorDirectional[2]);
    }
}

static void bindVcsPs2WorldMaterial(const CWorldMesh& mesh,bool nativeScenery) {
    if(gStoriesConsoleProfile!=2)return;
    const bool litNativeModel=nativeScenery&&mesh.nativeHasNormals;
    if(litNativeModel)bindVcsPs2LocalLights(nullptr,true);
    const float intensity=litNativeModel?mesh.nativeMaterialEffect:0.0f;
    const GLuint reflection=intensity>0.0f&&gPs2EnvironmentReady?gPs2EnvironmentTexture:0;
    bindVcsPs2Material(intensity);
    if(VcsDx::active()) {
        VcsDx::setPs2BudokaiReflection(false);
        VcsDx::setMaterialEffect(intensity);
        VcsDx::setDualTexture(reflection,reflection?2:0,intensity);
    } else if(gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform1i&&pglActiveTexture) {
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2BudokaiReflection"),0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDualTextureMode"),reflection?2:0);
        pglActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,reflection);
        pglActiveTexture(GL_TEXTURE0);
    }
}

static bool WorldUsesNativeAlpha() {
    return gOpenGlRenderMode==eOpenGlRenderMode::Stories&&
        gPrelightViewMode!=ePrelightViewMode::Raw;
}

static void bindVcsPspWorldAlphaPass(unsigned pass) {
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(pass==0?GL_GREATER:GL_LESS,240.0f/255.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(pass==0?GL_TRUE:GL_FALSE);
}

static void bindAeroSurfaceKind(eShaderKind materialKind,bool worldSurface) {
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroGroundResponse"),
        gAeroQuality >= 2 ? 1 : 0);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroGroundTexture"),0);
    const float surface=materialKind==eShaderKind::Vehicle?.42f:
        materialKind==eShaderKind::Generic?.08f:.02f;
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroWorld"),worldSurface?1:0);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroMaterialKind"),int(materialKind));
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uAeroSurface"),surface);
}

static bool ShaderUsesWorldView(eShaderKind materialKind) {
    return gActive || gPlayerCameraEnabled ||
        materialKind==eShaderKind::World || materialKind==eShaderKind::Vegetation;
}

static GLuint gUltraCloudTexture=0;
static uint64_t gUltraCloudUploaded=0;
static void updateUltraCloudShadow() {
    auto& clouds=VcsUltraCloudShadow;
    clouds.update(UltraFrame);
    if(VcsDx::active()) {VcsDx::setAeroUltraCloudShadow(&clouds);return;}
    if(!pglActiveTexture)return;
    if(!clouds.enabled||!clouds.initialized||gUltraCloudUploaded==clouds.generation)return;
    using UploadBindBuffer=void(APIENTRY*)(GLenum,GLuint);
    const auto uploadBindBuffer=reinterpret_cast<UploadBindBuffer>(getOpenGlProcAddress("glBindBuffer"));
    GLint unpackBuffer=0;
    if(uploadBindBuffer){glGetIntegerv(0x88EF,&unpackBuffer);uploadBindBuffer(0x88EC,0);}
    GLint active=GL_TEXTURE0,binding=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    pglActiveTexture(GL_TEXTURE0+13);glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    const bool create=!gUltraCloudTexture;
    if(create)glGenTextures(1,&gUltraCloudTexture);
    glBindTexture(GL_TEXTURE_2D,gUltraCloudTexture);
    GLint alignment=0,rowLength=0,skipRows=0,skipPixels=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowLength);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    if(create) {
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CUltraCloudShadowState::Resolution,
            CUltraCloudShadowState::Resolution,0,GL_RGBA,GL_UNSIGNED_BYTE,clouds.rgba.data());
    } else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CUltraCloudShadowState::Resolution,
        CUltraCloudShadowState::Resolution,GL_RGBA,GL_UNSIGNED_BYTE,clouds.rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);
    glBindTexture(GL_TEXTURE_2D,GLuint(binding));pglActiveTexture(GLenum(active));
    if(uploadBindBuffer)uploadBindBuffer(0x88EC,GLuint(unpackBuffer));
    gUltraCloudUploaded=clouds.generation;
}

static GLuint gUltraDiffuseTexture=0;
static uint64_t gUltraDiffuseUploaded=0;
static void uploadUltraDiffuseVolume() {
    updateUltraCloudShadow();
    if(VcsDx::active()) {VcsDx::setAeroUltraDiffuseVolume(&UltraProbeVolume);return;}
    if(!pglActiveTexture)return;
    if(!UltraProbeVolume.initialized||gUltraDiffuseUploaded==UltraProbeVolume.generation)return;
    using UploadBindBuffer=void(APIENTRY*)(GLenum,GLuint);
    const auto uploadBindBuffer=reinterpret_cast<UploadBindBuffer>(getOpenGlProcAddress("glBindBuffer"));
    GLint unpackBuffer=0;
    if(uploadBindBuffer){glGetIntegerv(0x88EF,&unpackBuffer);uploadBindBuffer(0x88EC,0);}
    GLint active=GL_TEXTURE0,binding=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    pglActiveTexture(GL_TEXTURE0+12);glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    const bool create=!gUltraDiffuseTexture;
    if(create)glGenTextures(1,&gUltraDiffuseTexture);
    glBindTexture(GL_TEXTURE_2D,gUltraDiffuseTexture);
    GLint unpackAlignment=0,unpackRowLength=0,unpackRows=0,unpackPixels=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpackAlignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&unpackRowLength);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&unpackRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&unpackPixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    if(create) {
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,0x8814,CUltraProbeVolume::TextureWidth,
            CUltraProbeVolume::TextureHeight,0,GL_RGBA,GL_FLOAT,UltraProbeVolume.texels.data());
    } else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CUltraProbeVolume::TextureWidth,
        CUltraProbeVolume::TextureHeight,GL_RGBA,GL_FLOAT,UltraProbeVolume.texels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpackAlignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,unpackRowLength);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,unpackRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,unpackPixels);
    glBindTexture(GL_TEXTURE_2D,GLuint(binding));pglActiveTexture(GLenum(active));
    if(uploadBindBuffer)uploadBindBuffer(0x88EC,GLuint(unpackBuffer));
    gUltraDiffuseUploaded=UltraProbeVolume.generation;
}

static void bindVcsUltraMaterialFrame(GLuint program,bool high) {
    if(!program||!pglGetUniformLocation)return;
    pglUniform1i(pglGetUniformLocation(program,"uUltraMaterialClass"),0);
    pglUniform1i(pglGetUniformLocation(program,"uUltraProbeAvailable"),0);
    using FrameVectorUniform=void(APIENTRY*)(GLint,GLsizei,const GLfloat*);
    const auto frameVector4=reinterpret_cast<FrameVectorUniform>(getOpenGlProcAddress("glUniform4fv"));
    const std::array<float,4> disabledGi{};
    if(frameVector4)frameVector4(pglGetUniformLocation(program,"uUltraGiParameters"),1,disabledGi.data());
    if(frameVector4)frameVector4(pglGetUniformLocation(program,"uUltraCloudOrigin"),1,disabledGi.data());
    if(!high)return;
    pglUniform3f(pglGetUniformLocation(program,"uUltraHullLight"),0,0,0);
    const auto weather=UltraWeather.shaderParameters(gAnimationTime);
    using VectorUniform=void(APIENTRY*)(GLint,GLsizei,const GLfloat*);
    const auto vector4=reinterpret_cast<VectorUniform>(getOpenGlProcAddress("glUniform4fv"));
    if(vector4)vector4(pglGetUniformLocation(program,"uUltraWeather"),1,weather.data());
    if(gUltraCloudTexture&&VcsUltraCloudShadow.enabled&&pglActiveTexture&&vector4) {
        GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
        pglActiveTexture(GL_TEXTURE0+13);glBindTexture(GL_TEXTURE_2D,gUltraCloudTexture);pglActiveTexture(GLenum(previous));
        pglUniform1i(pglGetUniformLocation(program,"uUltraCloudShadowTexture"),13);
        vector4(pglGetUniformLocation(program,"uUltraCloudOrigin"),1,VcsUltraCloudShadow.origin.data());
        vector4(pglGetUniformLocation(program,"uUltraCloudProjection"),1,VcsUltraCloudShadow.projection.data());
    }
    if(gUltraDiffuseTexture&&UltraProbeVolume.initialized&&pglActiveTexture&&vector4) {
        GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
        pglActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,gUltraDiffuseTexture);pglActiveTexture(GLenum(previous));
        pglUniform1i(pglGetUniformLocation(program,"uUltraGiTexture"),12);
        const auto origin=UltraProbeVolume.shaderOrigin(),parameters=UltraProbeVolume.shaderParameters();
        vector4(pglGetUniformLocation(program,"uUltraGiOrigin"),1,origin.data());
        vector4(pglGetUniformLocation(program,"uUltraGiParameters"),1,parameters.data());
    }
    float inverse[16]{};
    using MatrixUniform=void(APIENTRY*)(GLint,GLsizei,GLboolean,const GLfloat*);
    const auto matrix=reinterpret_cast<MatrixUniform>(getOpenGlProcAddress("glUniformMatrix4fv"));
    if(matrix&&aeroInverse(gStoriesView,inverse))matrix(pglGetUniformLocation(program,"uUltraEyeToWorld"),1,GL_FALSE,inverse);
    const auto& probe=gVehicleEnvironment;
    const bool ready=probe.ready&&probe.irradianceFaces==63&&probe.texture&&pglActiveTexture;
    if(!ready)return;
    GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
    pglActiveTexture(GL_TEXTURE0+8);glBindTexture(GL_TEXTURE_2D,probe.texture);pglActiveTexture(GLenum(previous));
    pglUniform1i(pglGetUniformLocation(program,"uUltraProbeTexture"),8);
    pglUniform1i(pglGetUniformLocation(program,"uUltraProbeAvailable"),1);
    pglUniform3f(pglGetUniformLocation(program,"uUltraProbeOrigin"),probe.position[0],probe.position[1],probe.position[2]);
    pglUniform3f(pglGetUniformLocation(program,"uUltraProbeMin"),probe.probeMinimum[0],probe.probeMinimum[1],probe.probeMinimum[2]);
    pglUniform3f(pglGetUniformLocation(program,"uUltraProbeMax"),probe.probeMaximum[0],probe.probeMaximum[1],probe.probeMaximum[2]);
    const auto vector3=reinterpret_cast<VectorUniform>(getOpenGlProcAddress("glUniform3fv"));
    if(vector3)vector3(pglGetUniformLocation(program,"uUltraProbeIrradiance[0]"),4,probe.diffuseIrradiance[0].data());
}

static bool beginStoriesShaderProgram(bool useTexture,eShaderKind kind=eShaderKind::Generic,
    bool worldMaterial=false, bool worldPatch=false) {
    gAeroTessellationActive = false;
    syncVcsConsoleLighting();
    const bool modelPreview=!gActive&&!worldMaterial&&
        (gMode==eMode::ModelFile||(gMode==eMode::DtzArchive&&
            gDtzEmbeddedPreviewKind==DtzEmbeddedPreviewKind::ModelFile));
    const bool budokaiReflection=gStoriesConsoleProfile==2&&!worldMaterial&&
        (kind==eShaderKind::Vehicle||(modelPreview&&
            kind==eShaderKind::Generic&&VcsReflectionWeaponModel(gModelFile)&&
             std::none_of(gModelFile.previewMaterialEnvironmentNames().begin(),
                 gModelFile.previewMaterialEnvironmentNames().end(),
                 [](const std::string& name){return normalizeMaterialTextureName(name)=="chromeenv";})));
    const bool worldView = ShaderUsesWorldView(kind);
    const auto& sky = gStoriesSky.state();
    const float fogStart = worldView ? sky.worldFogStart : sky.previewFogStart;
    const float farClip = worldView ? sky.worldFarClip : sky.previewFarClip;
    const auto pspFog=PspFogParameters(farClip,fogStart);
    const auto pspLighting=gStoriesConsoleProfile==3?
        PspLightingColors({sky.ambientBlur.r,sky.ambientBlur.g,sky.ambientBlur.b},
            {sky.objectAmbientBlur.r,sky.objectAmbientBlur.g,sky.objectAmbientBlur.b},
            gDtzArchive.isPsp() ? unsigned(gPspMenuSettings.brightness) : 288u):
        CPspLightingColors{};
    const auto objectAmbient=gStoriesConsoleProfile==3?pspLighting.objectAmbient:
        std::array<float,3>{sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b};
    const auto consoleEmissive=gStoriesConsoleProfile==3?pspLighting.worldEmissive:
        std::array<float,3>{sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b};
    const auto fogColor=gStoriesConsoleProfile==3?
        PspFogColor({sky.zenith.r,sky.zenith.g,sky.zenith.b},
            {sky.horizon.r,sky.horizon.g,sky.horizon.b}):
        (gStoriesConsoleProfile==2)?
        Ps2FogColor({sky.zenith.r,sky.zenith.g,sky.zenith.b},
            {sky.horizon.r,sky.horizon.g,sky.horizon.b}):
        std::array<float,3>{sky.fog.r,sky.fog.g,sky.fog.b};
    const bool ps2=gStoriesConsoleProfile==2;
    const auto ps2Selected=Ps2SelectLighting(
        {sky.ambient.r,sky.ambient.g,sky.ambient.b},
        {sky.ambientBlur.r,sky.ambientBlur.g,sky.ambientBlur.b},
        {sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b},
        {sky.objectAmbientBlur.r,sky.objectAmbientBlur.g,sky.objectAmbientBlur.b},
        {sky.directional.r,sky.directional.g,sky.directional.b});
    const auto ps2Lighting=Ps2LightingColors(ePs2LightingGame::ViceCityStories,
        {sky.ambient.r,sky.ambient.g,sky.ambient.b},ps2Selected.worldAmbient,
        ps2Selected.objectAmbient,ps2Selected.directional);
    const auto ps2Fog=Ps2FogParameters(fogStart,farClip);
    const auto ps2EnvironmentBasis=Ps2EnvironmentBasis(
        {-gStoriesView[2],-gStoriesView[6],-gStoriesView[10]});
    const auto ps2EnvironmentS=Ps2EyeDirection(gStoriesView,ps2EnvironmentBasis.s);
    const auto ps2EnvironmentT=Ps2EyeDirection(gStoriesView,ps2EnvironmentBasis.t);
    const bool aeroMoon=gAeroEnabled&&gAeroQuality==4&&gAeroNightLight.active;
    const auto sunlight=aeroMoon?gAeroNightLight.direction:StoriesLightDirection(sky);
    if(VcsDx::active()) {
        VcsDx::setGraphicsQuality(gDisplaySettings.graphicsQuality,
            gOpenGlRenderMode==eOpenGlRenderMode::Stories&&GraphicsQualityProfile());
        const float consoleAmbient[]={sky.ambient.r,sky.ambient.g,sky.ambient.b};
        const float directional[]={sky.directional.r,sky.directional.g,sky.directional.b};
        auto sunDirection=sunlight;
        if(ps2||gNeoEnabled||StoriesPspShaderProfile(gStoriesConsoleProfile)||kind==eShaderKind::Vehicle||kind==eShaderKind::Generic) {
            float viewLight[3];
            for(int axis=0;axis<3;++axis)
                viewLight[axis]=gStoriesView[axis]*sunDirection[0]+gStoriesView[4+axis]*sunDirection[1]+
                    gStoriesView[8+axis]*sunDirection[2];
            std::copy_n(viewLight,3,sunDirection.begin());
        }
        if(ps2)sunDirection=Ps2NormalizeLightDirection(sunDirection);
        int mode=0;
        if(gOpenGlRenderMode==eOpenGlRenderMode::Textured)mode=1;
        else if(gOpenGlRenderMode==eOpenGlRenderMode::Solid)mode=2;
        else if(gOpenGlRenderMode==eOpenGlRenderMode::Wireframe)mode=3;
        const int prelight=gPrelightViewMode==ePrelightViewMode::Raw?1:gPrelightViewMode==ePrelightViewMode::Off?2:0;
        const bool aeroLighting=gAeroEnabled&&(mode==0||mode==2)&&prelight==0;
        const bool started=VcsDx::beginSurface(true,kind,useTexture,mode,prelight,
            objectAmbient.data(),directional,fogColor.data(),sunDirection.data(),fogStart,farClip,
            gNeoEnabled ? 4 : gStoriesConsoleProfile,gStoriesView,
            consoleAmbient,consoleEmissive.data(),2.0f,gPspEnvironmentStrength,
            aeroLighting&&(!VcsDx::direct3D11()||gAeroQuality==4));
        if(started&&!(VcsDx::direct3D11()&&!gActive)) {
            const bool high=aeroLighting&&gAeroQuality==4;
            float inverse[16]{};
            if(aeroInverse(gStoriesView,inverse))VcsDx::setAeroUltraFrame(high,inverse,
                UltraWeather.shaderParameters(gAnimationTime),&gVehicleEnvironment);
            else VcsDx::setAeroUltraFrame(false,nullptr,{},nullptr);
            VcsDx::setAeroUltraMaterial(0);
        }
        if(started&&VcsDx::direct3D11()) {
            const bool mapLights=worldMaterial&&MapViewerActive()&&gOpenGlShow2dfxLights&&
                DrawFlags.effects&&gAeroMaterialLights.count>0;
            const bool aeroSurface=(gActive||mapLights)&&aeroLighting&&Dx11AeroQualityAvailable(gAeroQuality);
            const float wet=NativeWetRoads(gStoriesSky.previousNativeWeather(),gStoriesSky.nativeWeather(),
                gStoriesSky.nativeWeatherInterpolation(),true);
            const bool tessellate=worldPatch&&gActive;
            VcsDx::aeroSurface11(aeroSurface,kind,worldMaterial,wet,gStoriesView,tessellate,gAeroQuality);
        }
        if(started&&ps2) {
            VcsDx::setPs2Lighting(ps2Lighting,ps2Fog);
            VcsDx::setPs2EnvironmentBasis(ps2EnvironmentS.data(),ps2EnvironmentT.data());
            VcsDx::setPs2BudokaiReflection(budokaiReflection);
        }
        if(started&&modelPreview&&gModelDualTextureEnabled&&gModelDualTextureId)
            VcsDx::setDualTexture(gModelDualTextureId,
                gModelDualTextureMode,gModelDualTextureStrength,gVehicleEnvironment.cameraView.data(),
                gVehicleEnvironment.faceSize,
                gModelDualTextureScale[0],gModelDualTextureScale[1],gModelDualTextureSecondUv?1:0);
        if(started&&!(VcsDx::direct3D11()&&!gActive)) {
            bindVcsPspLocalLights();
            bindVcsPs2LocalLights(nullptr,worldView);
        }
        return started;
    }
    if (worldPatch && AeroTessellationEnabled()) {
        gStoriesShaderProgram = gStoriesShaderPrograms[40].program;
        gStoriesShaderReady = true;
        gAeroTessellationActive = true;
    } else if (!buildStoriesShaderProgram(kind)) {stopStoriesShaderProgram();return false;}
    if (!pglUseProgram || gStoriesShaderProgram == 0) return false;
    if(useTexture&&!worldMaterial)applyVcsMaterialTextureQuality();

    pglUseProgram(gStoriesShaderProgram);
    if (gAeroTessellationActive) {
        pglPatchParameteri(GLenum(0x8E72), 3);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uTessellationLevel"), 6.0f);
        const int actorPatch=!worldMaterial?(kind==eShaderKind::Pedestrian?1:
            kind==eShaderKind::Vehicle?2:0):0;
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uCharacterTessellation"),actorPatch);
        GLint patchViewport[4]{};glGetIntegerv(GL_VIEWPORT,patchViewport);
        pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uTessellationViewport"),
            float(patchViewport[2]),float(patchViewport[3]));
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uTessellationWorldPerEye"),
            1.f/std::max(.000001f,std::hypot(gStoriesView[0],gStoriesView[1],gStoriesView[2])));
        // # The patch program is shared by terrain and actors. Never carry a world material's height state into a character draw.
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDisplacementEnabled"), 0);
    }
    if(gAeroEnabled){
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uGeometryAoEnabled"),0);
        bindAeroNormal(0);
        bindAeroMicroNormal(0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroCharacterMaterial"),0);
        bindVcsUltraMaterialFrame(gStoriesShaderProgram,gAeroQuality==4);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uActorShadowEnabled"),gAeroActorShadowActive?1:0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uActorShadowMap"),4);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uActorShadowTexel"),gAeroActorShadow.texel());
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uActorLocalShadowMap"),4);
        using ActorLightUniform=void(APIENTRY*)(GLint,GLfloat,GLfloat,GLfloat,GLfloat);
        const auto actorLightUniform=reinterpret_cast<ActorLightUniform>(getOpenGlProcAddress("glUniform4f"));
        if(actorLightUniform)actorLightUniform(pglGetUniformLocation(gStoriesShaderProgram,"uActorLocalShadowLight"),
            gAeroActorLocalShadowLight[0],gAeroActorLocalShadowLight[1],gAeroActorLocalShadowLight[2],
            gAeroActorShadowActive?gAeroActorLocalShadowLight[3]:0.0f);
        if(gAeroActorShadowActive&&gAeroActorLocalShadowLight[3]>0.0f)
            pglUniformMatrix4fv(pglGetUniformLocation(gStoriesShaderProgram,"uActorLocalShadowMatrix"),1,GL_FALSE,
                gAeroActorShadow.eyeMatrix().data());
        if(gAeroActorShadowActive&&pglActiveTexture){
            pglActiveTexture(GL_TEXTURE0+4);
            glBindTexture(GL_TEXTURE_2D,gAeroActorShadow.texture());
            pglActiveTexture(GL_TEXTURE0);
        }
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uDeferred"),aeroDeferredActive?1:0);
        if(aeroDeferredActive){const GLenum buffers[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT0+1,GL_COLOR_ATTACHMENT0+2,GL_COLOR_ATTACHMENT0+3};aeroDrawBuffers(4,buffers);}

        if(!worldMaterial) {
            GLint textureWidth=0,textureHeight=0;
            if(useTexture){glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&textureWidth);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&textureHeight);}
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uDitherTexel"),textureWidth>0?1.f/textureWidth:0,textureHeight>0?1.f/textureHeight:0,textureWidth>0?1.f:0.f);
        }
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uMikkTangent"),
            !worldMaterial&&gMode==eMode::ModelFile&&gAeroHasTangents);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uVertexNormal"),
            worldMaterial||kind==eShaderKind::Vehicle||kind==eShaderKind::Pedestrian||
            kind==eShaderKind::Generic);
    }
    GLint loc = pglGetUniformLocation(gStoriesShaderProgram, "tex0");
    if (loc >= 0) pglUniform1i(loc, 0);
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uNativeMaterialEffect"),0.0f);
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uChristmasNeutralAmount"),0.0f);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2BudokaiReflection"),budokaiReflection?1:0);
    const bool dual = modelPreview &&
        gModelDualTextureEnabled && pglActiveTexture && !VcsDx::active() &&
        gModelDualTextureMode>0 && gModelDualTextureId!=0;
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram, "tex1"), 1);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram, "uDualTextureUvSet"),
        dual && gModelDualTextureSecondUv && pglMultiTexCoord2f ? 1 : 0);
    pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram, "uDualTextureMode"), dual ? gModelDualTextureMode : 0);
    pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram, "uDualTextureStrength"), gModelDualTextureStrength);
    pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram, "uDualTextureScale"), gModelDualTextureScale[0], gModelDualTextureScale[1], 0);
    if (dual) {
        pglActiveTexture(GL_TEXTURE0 + 1);
        glBindTexture(GL_TEXTURE_2D, gModelDualTextureId);
        pglActiveTexture(GL_TEXTURE0);
        if(gModelDualTextureMode==4) {
            const auto basis=EnvironmentEyeToWorld(gVehicleEnvironment.cameraView.data());
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewRight"),basis[0][0],basis[0][1],basis[0][2]);
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewUp"),basis[1][0],basis[1][1],basis[1][2]);
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentViewBack"),basis[2][0],basis[2][1],basis[2][2]);
            pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uEnvironmentFaceSize"),float(gVehicleEnvironment.faceSize));
        }
    }
    bindVcsPspEnvironmentUniforms(dual?gModelDualTextureId:0);
    if(gNeoEnabled){
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram, "uReflectionFlags"), DebugGraphics.ReflectionFlags());
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram, "uLightingMode"),
            kind == eShaderKind::Vehicle ? DebugGraphics.vehicle : kind == eShaderKind::World ? DebugGraphics.world : 0);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram, "uRimStrength"),
            kind == eShaderKind::Pedestrian && DebugGraphics.rimLight ? DebugGraphics.rimStrength : 0.f);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uNeoVehicle"),kind==eShaderKind::Vehicle);
        GLfloat lightPosition[4]={sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ,0.f};
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uNeoLightDirection"),
            lightPosition[0],lightPosition[1],lightPosition[2]);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uSkyGfxGame"),
            1);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uReflection"),dual?.25f:0.f);
        using Uniform4=void (APIENTRY*)(GLint,GLfloat,GLfloat,GLfloat,GLfloat);
        auto uniform4=reinterpret_cast<Uniform4>(getOpenGlProcAddress("glUniform4f"));
        float lm=dual?gModelDualTextureStrength:0.f;
        if(uniform4)uniform4(pglGetUniformLocation(gStoriesShaderProgram,"u_lightMap"),lm,lm,lm,1.f);
    }
    if(gNeoEnabled){
        if(!useTexture){
            static GLuint white=0;if(!white||!glIsTexture(white)){
                const uint8_t pixel[4]={255,255,255,255};glGenTextures(1,&white);glBindTexture(GL_TEXTURE_2D,white);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            }else glBindTexture(GL_TEXTURE_2D,white);
        }
    }
    if(gAeroEnabled){
        aeroPointUniforms(gStoriesShaderProgram);
        bindAeroForwardReflections(gStoriesShaderProgram,worldView);
        const bool worldSurface=kind==eShaderKind::World;
        const auto aeroMaterialKind=gAeroQuality>=2&&modelPreview&&
            gModelFile.modelKind()==eModelKind::WorldModel?eShaderKind::World:kind;
        bindAeroSurfaceKind(aeroMaterialKind,(worldSurface&&worldView)||aeroMaterialKind==eShaderKind::World);
        const auto& quality=VcsAeroQuality(gAeroQuality);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uUltraHigh"),
            gAeroQuality==4?1:0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uAeroMoonShadow"),aeroMoon?1:0);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uAeroMoonShadowStrength"),gAeroNightLight.shadowStrength);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uLightingModel"),quality.lightingModel);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uHeightScale"),quality.heightScale);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uEmissiveStrength"),0.0f);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uMoonVisibility"),gAeroMoonVisibility);
        const auto ivGrade=VcsIvGrade(gStoriesSky.time(),sky.rainIntensity);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uIvTint"),ivGrade.tint[0],ivGrade.tint[1],ivGrade.tint[2]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uIvParams"),ivGrade.desaturation,ivGrade.contrast,ivGrade.gamma);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uSunVisibility"),gAeroSunVisibility);
        const auto environmentColour=[&](const char* name,const CSkyColor& colour) {
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,name),colour.r,colour.g,colour.b);
        };
        environmentColour("uAeroSkyTop",sky.zenith);
        environmentColour("uAeroSkyHorizon",sky.horizon);
        environmentColour("uAeroSkyGround",sky.lower);
        environmentColour("uAeroSunColor",aeroMoon||gAeroMoonVisibility>gAeroSunVisibility?sky.moon:sky.sunCore);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uShadowMap"),2);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uShadowReady"),gAeroShadowReady?1:0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uShadowWide"),gAeroQuality>=2);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uShadowTexel"),1.0f/float(gAeroShadowSize));
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uShadowCascadeCount"),gAeroCascades.valid?3:0);
        if(gAeroCascades.valid) {
            pglUniformMatrix4fv(pglGetUniformLocation(gStoriesShaderProgram,"uShadowCascadeMatrix[0]"),3,GL_FALSE,
                gAeroCascades.eyeToLight[0].data());
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uShadowCascadeSplits"),
                gAeroCascades.splits[0],gAeroCascades.splits[1],gAeroCascades.splits[2]);
        }
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uAoStrength"),0.0f);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uGloss"),gAeroGloss);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uLightEye"),gAeroLightEye[0],gAeroLightEye[1],gAeroLightEye[2]);
        if(pglActiveTexture){pglActiveTexture(GL_TEXTURE0+2);glBindTexture(GL_TEXTURE_2D,gAeroDepth);pglActiveTexture(GL_TEXTURE0);}
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uUseTexture");
    if (loc >= 0) pglUniform1i(loc, useTexture ? 1 : 0);
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uRenderMode");
    if (loc >= 0) {
        int mode = 0;
        if (gOpenGlRenderMode == eOpenGlRenderMode::Textured) mode = 1;
        else if (gOpenGlRenderMode == eOpenGlRenderMode::Solid) mode = 2;
        else if (gOpenGlRenderMode == eOpenGlRenderMode::Wireframe) mode = 3;
        pglUniform1i(loc, mode);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uPrelightMode");
    if (loc >= 0) {
        int prelightMode = 0;
        if (gPrelightViewMode == ePrelightViewMode::Raw) prelightMode = 1;
        else if (gPrelightViewMode == ePrelightViewMode::Off) prelightMode = 2;
        pglUniform1i(loc, prelightMode);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uFogColor");
    if (loc >= 0) {
        pglUniform3f(loc,fogColor[0],fogColor[1],fogColor[2]);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uConsoleAmbient");
    if (loc >= 0) pglUniform3f(loc, sky.ambient.r, sky.ambient.g, sky.ambient.b);
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uConsoleEmissive");
    if (loc >= 0) {
        pglUniform3f(loc,consoleEmissive[0],consoleEmissive[1],consoleEmissive[2]);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uAmbientColor");
    if (loc >= 0) {
        const auto& color=aeroMoon?gAeroNightLight.ambient:objectAmbient;
        pglUniform3f(loc,color[0],color[1],color[2]);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uDirectionalColor");
    if (loc >= 0) {
        if(aeroMoon)pglUniform3f(loc,gAeroNightLight.direct[0],gAeroNightLight.direct[1],gAeroNightLight.direct[2]);
        else pglUniform3f(loc,sky.directional.r,sky.directional.g,sky.directional.b);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uSunDirection");
    if (loc >= 0) {
        pglUniform3f(loc,sunlight[0],sunlight[1],sunlight[2]);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uLightEye");
    if (loc >= 0) {
        std::array<float,3> eyeLight{};
        for(int axis=0;axis<3;++axis)
            eyeLight[axis]=gStoriesView[axis]*sunlight[0]+gStoriesView[4+axis]*sunlight[1]+gStoriesView[8+axis]*sunlight[2];
        if(ps2)eyeLight=Ps2NormalizeLightDirection(eyeLight);
        pglUniform3f(loc,eyeLight[0],eyeLight[1],eyeLight[2]);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uPs2ColorScale");
    if (loc >= 0) {
        const bool prelitWorld=kind==eShaderKind::World||kind==eShaderKind::Vegetation;
        pglUniform1f(loc,prelitWorld&&useTexture?255.0f/128.0f:1.0f);
    }
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uFogStart");
    if (loc >= 0) pglUniform1f(loc,fogStart);
    loc = pglGetUniformLocation(gStoriesShaderProgram, "uFarClip");
    if (loc >= 0) pglUniform1f(loc,gStoriesConsoleProfile==3?pspFog.farClip:farClip);
    if(ps2) {
        using Uniform4=void (APIENTRY*)(GLint,GLfloat,GLfloat,GLfloat,GLfloat);
        const auto uniform4=reinterpret_cast<Uniform4>(getOpenGlProcAddress("glUniform4f"));
        const auto vector4=[&](const char* name,const std::array<float,4>& value) {
            if(uniform4)uniform4(pglGetUniformLocation(gStoriesShaderProgram,name),
                value[0],value[1],value[2],value[3]);
        };
        vector4("uPs2WorldMultiplier",ps2Lighting.world.multiplier);
        vector4("uPs2WorldAdditive",ps2Lighting.world.additive);
        vector4("uPs2ColorCeiling",ps2Lighting.world.ceiling);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2ActorAmbient"),
            ps2Lighting.actorAmbient[0],ps2Lighting.actorAmbient[1],ps2Lighting.actorAmbient[2]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2DirectionalColor"),
            ps2Lighting.actorDirectional[0],ps2Lighting.actorDirectional[1],ps2Lighting.actorDirectional[2]);
        for(const char* name:{"uPs2ExtraLightColor0","uPs2ExtraLightColor1","uPs2ExtraLightColor2"})
            pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,name),0,0,0);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2Fog"),ps2Fog.slope,
            ps2Fog.intercept,ps2Fog.enabled?1.0f:0.0f);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2EnvironmentS"),
            ps2EnvironmentS[0],ps2EnvironmentS[1],ps2EnvironmentS[2]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2EnvironmentT"),
            ps2EnvironmentT[0],ps2EnvironmentT[1],ps2EnvironmentT[2]);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2TextureFunction"),0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2TextureAlpha"),1);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2NativeTextureAlpha"),1);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPs2PrelitModel"),0);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPs2EnvironmentCoefficient"),0);
        bindVcsPs2LocalLights(nullptr,worldView);
    }
    if(gStoriesConsoleProfile==3) {
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT,viewport);
        const auto rasterScale=PspTextureRasterScale(viewport[2],viewport[3]);
        pglUniform2f(pglGetUniformLocation(gStoriesShaderProgram,"uPspRasterScale"),rasterScale[0],rasterScale[1]);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspFogSlope"),pspFog.slope);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureScale"),2.0f);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPspEnvironmentS"),
            gStoriesView[0],gStoriesView[1],gStoriesView[2]);
        pglUniform3f(pglGetUniformLocation(gStoriesShaderProgram,"uPspEnvironmentT"),
            -gStoriesView[8],-gStoriesView[9],-gStoriesView[10]);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspEnvironmentStrength"),gPspEnvironmentStrength);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureLodMode"),0);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspTextureLodSlope"),1.0f);
        pglUniform1f(pglGetUniformLocation(gStoriesShaderProgram,"uPspDepthOffset"),0.0f);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uPspPrelitModel"),0);
        pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uChristmasGround"),0);
        bindVcsPspTextureUniforms(useTexture);
        bindVcsPspLocalLights();
    }
    return true;
}

struct CWorldPassShader {
    bool bound=false;
    bool compiledMaterialBound=false;
    bool ps2World=false;
    bool textured=false;
    eShaderKind kind=eShaderKind::World;

    void bind(bool useTexture,eShaderKind materialKind) {
        if(gOpenGlRenderMode!=eOpenGlRenderMode::Stories)return;
        const bool reuse=!gNeoEnabled&&(!VcsDx::active()||
                (VcsDx::direct3D11()&&gStoriesConsoleProfile<0));
        ps2World=reuse&&!VcsDx::active()&&!gAeroEnabled&&(gStoriesConsoleProfile==2);
        // # Both console world and vegetation slots use the same PS2 shaders.
        if(ps2World&&materialKind==eShaderKind::Vegetation)materialKind=eShaderKind::World;
        if(bound&&reuse&&textured==useTexture&&kind==materialKind)return;
        if(bound&&ps2World&&kind==materialKind&&kind==eShaderKind::World) {
            pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uUseTexture"),useTexture?1:0);
            textured=useTexture;
            return;
        }
        if(bound&&reuse&&!VcsDx::active()&&gAeroTessellationActive&&
            ShaderUsesWorldView(kind)==ShaderUsesWorldView(materialKind)) {
            // # Terrain and vegetation share this linked program, its framebuffer, reflection textures and camera lighting throughout the world pass.
            if(textured!=useTexture)
                pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uUseTexture"),useTexture?1:0);
            if(kind!=materialKind)
                bindAeroSurfaceKind(materialKind,materialKind==eShaderKind::World);
        } else {
            compiledMaterialBound=false;
            bound=beginStoriesShaderProgram(useTexture,materialKind,true,true);
        }
        textured=useTexture;
        kind=materialKind;
    }

    void bindPs2Material(const CWorldMesh& mesh,bool nativeScenery) {
        if(gStoriesConsoleProfile!=2)return;
        // # Compiled PS2 scenery shares the same unlit material. Native model lights and reflections still depend on the current placement.
        const bool compiled=bound&&ps2World&&!nativeScenery&&kind==eShaderKind::World;
        if(!compiled||!compiledMaterialBound)bindVcsPs2WorldMaterial(mesh,nativeScenery);
        compiledMaterialBound=compiled;
    }
};

static void setupFixedPipelineStoriesLighting(bool lit) {
    if (!lit) {
        glDisable(GL_LIGHTING);
        glDisable(GL_COLOR_MATERIAL);
        return;
    }

    glEnable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_LIGHT0);
    glDisable(GL_LIGHT1);
    glEnable(GL_NORMALIZE);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    const CSkyState& sky = gStoriesSky.state();
    GLfloat ambientModel[] = {sky.objectAmbient.r, sky.objectAmbient.g, sky.objectAmbient.b, 1.0f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambientModel);
    const auto sunlight=StoriesLightDirection(sky);
    GLfloat light0Pos[] = {sunlight[0],sunlight[1],sunlight[2],0.0f};
    GLfloat light0Diffuse[] = {sky.directional.r, sky.directional.g, sky.directional.b, 1.0f};
    GLfloat light0Spec[] = {0.0f, 0.0f, 0.0f, 1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, light0Pos);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, light0Diffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, light0Spec);
    GLfloat materialSpec[] = {0.0f, 0.0f, 0.0f, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, materialSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 0.0f);
}
