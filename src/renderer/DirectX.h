// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// # Dispatch the existing immediate-mode frontend to OpenGL or native Direct3D 9 / 11.
#ifdef _WIN32
#include <windows.h>
#endif
#ifdef __ANDROID__
#include <GLES3/gl3.h>
#else
#include <GL/gl.h>
#endif
#include <string>
#include <array>
#include <cstdint>
#include <vector>
#include "src/shaders/Shaders.h"
#include "PS2Lighting.h"
#include "PS2Postfx.h"
#include "GraphicsQuality.h"
struct CVehicleEnvironmentState;
struct CUltraProbeVolume;
struct CUltraCloudShadowState;
struct CScreenDropletCamera;
struct RgbaImage;
struct CHeatHazeFrame;
struct CUnderwaterFrame;
struct CParticle;
struct CVector;
enum class eUltraLowParticleMaterial;
struct CUltraLowParticleQuad;
namespace VcsWeaponFinishDraw { struct Vertex; struct Light; }
namespace revcs_ray_shadows { struct Scene; }

namespace VcsDx {
struct WaterSettings {
    float time=0,wind=0,rain=0,sunVisibility=1,moonVisibility=0,fogStart=0,fogEnd=1;
    std::array<float,3> horizon{},zenith{},lower{},sunDirection{},sunColor{},moonDirection{},moonColor{},fogColor{},camera{};
    bool textured=false,ultraHigh=false,lava=false,lavaUltra=false;
    GLuint spectrumTexture=0,reflectionTexture=0,environmentTexture=0;
    float reflectionHeight=0;
    std::array<float,16> reflectionMatrix{};
    const uint8_t* reactionPixels=nullptr;
    int reactionWidth=0,reactionHeight=0;
    float reactionOriginX=0,reactionOriginY=0,reactionExtent=1;
};
#ifdef REVCS_ENABLE_DIRECTX
struct IndexedTextureVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};
struct IndexedTextureMesh;
IndexedTextureMesh* createIndexedTextureMesh(const std::vector<IndexedTextureVertex>& vertices,
    const std::vector<uint32_t>& indices);
void releaseIndexedTextureMesh(IndexedTextureMesh*& mesh);
void drawIndexedTextureMesh(const IndexedTextureMesh& mesh, unsigned firstIndex, unsigned count, bool vertexColor);
struct WeaponFinishMesh;
WeaponFinishMesh* createWeaponFinishMesh(const std::vector<VcsWeaponFinishDraw::Vertex>& vertices,
    const std::vector<uint32_t>& indices);
void releaseWeaponFinishMesh(WeaponFinishMesh*& mesh);
void drawWeaponFinishMesh(const WeaponFinishMesh& mesh, const VcsWeaponFinishDraw::Light& light);
void setGraphicsQuality(const CGraphicsQualitySettings& settings,bool targetProfile);
float maximumAnisotropy();
void drawFxaa();
bool active();
bool direct3D11();
bool prepareShaderProfile(int profile);
void setInspectionRendering(bool enabled);
void setDirectGameplayRendering(bool enabled);
bool directGameplayRendering();
std::string geometryFrameStatus();
void aeroSurface11(bool enabled,eShaderKind kind,bool world,float wet,const float* view,
    bool tessellate=false,int quality=4);
void aeroGround11(bool ground,bool preparedGeometry,bool preparedGrass);
void traceTessellation11(bool enabled);
std::string tessellationTimings11();
void aeroDetail11(GLuint detailTexture,float pomDepth=0.f);
void worldCutout11(bool enabled);
void aeroPalmDetail11(GLuint detailTexture,float sunEyeX,float sunEyeY,float sunEyeZ,float strength,float pomDepth=0.f);
const std::string& adapterDescription();
void setUnlimitedPresentation(bool enabled);
bool requested();
int savedRenderer();
bool saveRenderer(int renderer);
void selectRenderer(int renderer);
const std::string& error();
const std::string& rendererStartupStatus();
bool tessellationAvailable11();
bool beginSurface(bool vcs, eShaderKind kind, bool texture, int mode, int prelight,
    const float* ambient, const float* directional, const float* fog, const float* sunDirection, float start, float end,
    int consoleProfile=-1,const float* cameraView=nullptr,const float* consoleAmbient=nullptr,
    const float* consoleEmissive=nullptr,float textureScale=1.0f,float environmentStrength=1.0f,bool aeroUltra=false);
void endSurface();
bool prepareUltraLowParticle(eUltraLowParticleMaterial material);
void drawUltraLowParticle(eUltraLowParticleMaterial material,const CUltraLowParticleQuad& quad);
bool beginPs2Clouds();
void endPs2Clouds();
bool beginWater(const WaterSettings& settings);
bool beginSoftParticles(const float* projection,const float* view);
bool prepareParticleWind(const std::vector<CParticle>& particles,float seconds,const CVector& wind);
void setParticleWindIndex(size_t index);
void setSoftParticleMaterial(float distance,bool fadeRgb);
void endSoftParticles();
void setPoolSurface11(bool enabled);
void endWater();
void setMaterialEffect(float strength);
void setAeroCharacterMaterial(int material);
void setAeroUltraMaterial(int material,float hullWaterHeight=0,float hullSun=0);
void setAeroUltraFrame(bool enabled,const float* eyeToWorld,const std::array<float,4>& weather,const CVehicleEnvironmentState* probe);
void setPrelightScale(float scale);
void setPspStripState(int lodMode,float lodSlope,float depthOffset);
void setPspPrelitModel(bool prelit);
void setPspChristmasGround(bool enabled);
void setChristmasSnowNeutralAmount(float amount);
void setPspLocalLight(unsigned index,const float* eyeDirection,const float* color);
void setPs2Lighting(const CPs2LightingColors& colors,const CPs2FogParameters& fog);
void setPs2PrelitModel(bool prelit);
void setPs2LocalLight(unsigned index,const float* eyeDirection,const float* color);
void setPs2EnvironmentCoefficient(float coefficient);
void setPs2BudokaiReflection(bool enabled);
void setPs2EnvironmentBasis(const float* s,const float* t);
void setSecondaryUv(float u,float v);
void setDualTexture(GLuint texture,int mode,float strength,const float* cameraView=nullptr,
    int faceSize=64,float scaleU=1.0f,float scaleV=1.0f,int uvSet=0);
GLuint beginVehicleEnvironmentCapture(int faceSize,std::string& error);
GLuint beginAuxiliaryEnvironmentCapture(unsigned slot,int faceSize,std::string& error);
void endAuxiliaryEnvironmentCapture();
void endVehicleEnvironmentCapture();
void releaseVehicleEnvironmentCapture();
GLuint vehicleEnvironmentTexture();
bool readVehicleEnvironmentFace(unsigned face,std::vector<uint8_t>& rgba);
void setAeroUltraDiffuseVolume(const CUltraProbeVolume* volume);
bool setAeroRayShadowScene(const revcs_ray_shadows::Scene* scene);
void activateAeroRayShadows(bool active);
bool aeroRayShadowsActive();
void beginAeroActorRayFrame();
bool setAeroActorRayScene(const revcs_ray_shadows::Scene* scene);
unsigned aeroActorRayCount();
void setAeroUltraCloudShadow(const CUltraCloudShadowState* clouds);
BOOL present(HDC dc);
void drawSpeedTunnel(float strength);
void drawFrameBlur(unsigned opacity);
void drawPs2PostEffects(const CPs2PostEffects& settings);
void drawHeatHaze(const CHeatHazeFrame& frame);
void drawAeroContactAo(float strength,int directions);
void setUnderwater(const CUnderwaterFrame& settings);
void drawUnderwater(const CUnderwaterFrame& settings);
void drawScreenDroplets(bool enabled,float gameSeconds,std::uint32_t waterSerial,
    std::uint32_t bloodSerial,float waterStrength,float bloodStrength,
    const CScreenDropletCamera& camera,bool lightweight=false,const RgbaImage* lensAtlas=nullptr);
bool captureFrame(std::vector<uint8_t>& rgba, int& width, int& height, std::string& error);
void glBegin(GLenum mode);
void glEnd();
void glVertex2f(GLfloat x, GLfloat y);
void glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void glVertex3fv(const GLfloat* p);
void glColor3f(GLfloat r, GLfloat g, GLfloat b);
void glColor3fv(const GLfloat* p);
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glColor4fv(const GLfloat* p);
void glColor3ub(GLubyte r, GLubyte g, GLubyte b);
void glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a);
void glNormal3f(GLfloat x, GLfloat y, GLfloat z);
void glTexCoord2f(GLfloat u, GLfloat v);
void glTexCoord4fv(const GLfloat* p);
void glEnable(GLenum cap);
void glDisable(GLenum cap);
GLboolean glIsEnabled(GLenum cap);
void glGetBooleanv(GLenum key,GLboolean* values);
void glEnableClientState(GLenum cap);
void glDisableClientState(GLenum cap);
void glClear(GLbitfield mask);
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glClearStencil(GLint value);
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a);
void glStencilFunc(GLenum func, GLint reference, GLuint mask);
void glStencilMask(GLuint mask);
void glStencilOp(GLenum fail, GLenum depthFail, GLenum depthPass);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h);
void glMatrixMode(GLenum mode);
void glLoadIdentity();
void glLoadMatrixf(const GLfloat* p);
void glLoadMatrixd(const GLdouble* p);
void glMultMatrixf(const GLfloat* p);
void glPushMatrix();
void glPopMatrix();
void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glScalef(GLfloat x, GLfloat y, GLfloat z);
void glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z);
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void glPushAttrib(GLbitfield mask);
void glPopAttrib();
void glPushClientAttrib(GLbitfield mask);
void glPopClientAttrib();
void glGetIntegerv(GLenum key, GLint* p);
void glGetFloatv(GLenum key, GLfloat* p);
void glGetDoublev(GLenum key, GLdouble* p);
void glGetTexEnviv(GLenum target, GLenum key, GLint* p);
void glGetTexLevelParameteriv(GLenum target,GLint level,GLenum key,GLint* value);
void glGetTexParameteriv(GLenum target,GLenum key,GLint* value);
GLenum glGetError();
GLboolean glIsTexture(GLuint texture);
void glGenTextures(GLsizei n, GLuint* p);
void glDeleteTextures(GLsizei n, const GLuint* p);
void glBindTexture(GLenum target, GLuint id);
void glTexParameteri(GLenum target, GLenum key, GLint value);
void glTexEnvi(GLenum target, GLenum key, GLint value);
void glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const GLvoid* pixels);
void glTexSubImage2D(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,
    GLenum format,GLenum type,const GLvoid* pixels);
void glPixelStorei(GLenum key, GLint value);
void glVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p);
void glColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p);
void glNormalPointer(GLenum type, GLsizei stride, const GLvoid* p);
void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p);
void glDrawArrays(GLenum mode, GLint first, GLsizei count);
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid* indices);
void glDepthFunc(GLenum value);
void glDepthMask(GLboolean value);
void glBlendFunc(GLenum src, GLenum dst);
void glAlphaFunc(GLenum func, GLclampf ref);
void glPolygonMode(GLenum face, GLenum mode);
void glPolygonOffset(GLfloat factor, GLfloat units);
void glCullFace(GLenum face);
void glFrontFace(GLenum winding);
void glLineWidth(GLfloat value);
void glPointSize(GLfloat value);
void glShadeModel(GLenum value);
void glHint(GLenum target, GLenum mode);
void glFogf(GLenum key, GLfloat value);
void glFogi(GLenum key, GLint value);
void glFogfv(GLenum key, const GLfloat* p);
void glLightModelfv(GLenum key, const GLfloat* p);
void glLightfv(GLenum light, GLenum key, const GLfloat* p);
void glMaterialf(GLenum face, GLenum key, GLfloat value);
void glMaterialfv(GLenum face, GLenum key, const GLfloat* p);
void glColorMaterial(GLenum face, GLenum mode);
GLuint glGenLists(GLsizei range);
void glDeleteLists(GLuint list, GLsizei range);
void glListBase(GLuint base);
void glCallLists(GLsizei n, GLenum type, const GLvoid* p);
void glRasterPos2f(GLfloat x, GLfloat y);
void glRasterPos2i(GLint x, GLint y);
void glDrawPixels(GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid* p);
void glFlush();
void glFinish();
HGLRC wglCreateContext(HDC dc);
BOOL wglDeleteContext(HGLRC context);
BOOL wglMakeCurrent(HDC dc, HGLRC context);
HGLRC wglGetCurrentContext();
HDC wglGetCurrentDC();
BOOL wglUseFontBitmapsW(HDC dc, DWORD first, DWORD count, DWORD base);
#else
inline void setGraphicsQuality(const CGraphicsQualitySettings&,bool) {}
inline float maximumAnisotropy() {return 1.0f;}
inline void drawFxaa() {}
inline void aeroSurface11(bool,eShaderKind,bool,float,const float*,bool=false,int=4){}
inline void aeroGround11(bool,bool,bool){}
inline void traceTessellation11(bool){}
inline std::string tessellationTimings11(){return {};}
inline void aeroDetail11(GLuint,float=0.f){}
inline void worldCutout11(bool){}
inline void aeroPalmDetail11(GLuint,float,float,float,float,float=0.f){}
inline bool direct3D11(){return false;}
inline bool prepareShaderProfile(int){return true;}
inline void setInspectionRendering(bool){}
inline void setDirectGameplayRendering(bool){}
inline bool directGameplayRendering(){return false;}
inline std::string geometryFrameStatus(){return {};}
inline const std::string& adapterDescription(){static const std::string empty;return empty;}
inline bool active() { return false; }
inline void setUnlimitedPresentation(bool) {}
inline bool requested() { return false; }
inline int savedRenderer() { return 0; }
inline bool saveRenderer(int renderer) { return renderer==0; }
inline void selectRenderer(int) {}
inline const std::string& error() { static const std::string value; return value; }
inline const std::string& rendererStartupStatus() { static const std::string value; return value; }
inline bool tessellationAvailable11() { return false; }
inline bool beginSurface(bool, eShaderKind, bool, int, int, const float*, const float*, const float*,
    const float*,float,float,int=-1,const float* =nullptr,const float* =nullptr,const float* =nullptr,
    float=1.0f,float=1.0f,bool=false) { return false; }
inline void setUnderwater(const CUnderwaterFrame&) {}
inline void drawHeatHaze(const CHeatHazeFrame&) {}
inline void drawAeroContactAo(float,int) {}
inline void drawUnderwater(const CUnderwaterFrame&) {}
inline void drawPs2PostEffects(const CPs2PostEffects&) {}
inline void drawScreenDroplets(bool,float,std::uint32_t,std::uint32_t,float,float,
    const CScreenDropletCamera&,bool=false,const RgbaImage* =nullptr) {}
inline void endSurface() {}
inline bool prepareUltraLowParticle(eUltraLowParticleMaterial material) {return false;}
inline void drawUltraLowParticle(eUltraLowParticleMaterial material,const CUltraLowParticleQuad&) {}
inline bool beginPs2Clouds() {return false;}
inline void endPs2Clouds() {}
inline bool beginWater(const WaterSettings&) {return false;}
inline bool beginSoftParticles(const float*,const float*) {return false;}
inline bool prepareParticleWind(const std::vector<CParticle>&,float,const CVector&) {return false;}
inline void setParticleWindIndex(size_t) {}
inline void setSoftParticleMaterial(float,bool) {}
inline void endSoftParticles() {}
inline void setPoolSurface11(bool) {}
inline void endWater() {}
inline void setMaterialEffect(float) {}
inline void setAeroCharacterMaterial(int) {}
inline void setAeroUltraMaterial(int,float=0,float=0) {}
inline void setAeroUltraFrame(bool,const float*,const std::array<float,4>&,const CVehicleEnvironmentState*) {}
inline void setPrelightScale(float) {}
inline void setPspStripState(int,float,float) {}
inline void setPspPrelitModel(bool) {}
inline void setPspChristmasGround(bool) {}
inline void setChristmasSnowNeutralAmount(float) {}
inline void setPspLocalLight(unsigned,const float*,const float*) {}
inline void setPs2Lighting(const CPs2LightingColors&,const CPs2FogParameters&) {}
inline void setPs2PrelitModel(bool) {}
inline void setPs2LocalLight(unsigned,const float*,const float*) {}
inline void setPs2EnvironmentCoefficient(float) {}
inline void setPs2BudokaiReflection(bool) {}
inline void setPs2EnvironmentBasis(const float*,const float*) {}
inline void setSecondaryUv(float,float) {}
inline void setDualTexture(GLuint,int,float,const float* =nullptr,int =64,float =1.0f,float =1.0f,int =0) {}
inline GLuint beginVehicleEnvironmentCapture(int,std::string&) {return 0;}
inline GLuint beginAuxiliaryEnvironmentCapture(unsigned,int,std::string&) {return 0;}
inline void endAuxiliaryEnvironmentCapture() {}
inline void endVehicleEnvironmentCapture() {}
inline void releaseVehicleEnvironmentCapture() {}
inline GLuint vehicleEnvironmentTexture() {return 0;}
inline bool readVehicleEnvironmentFace(unsigned,std::vector<uint8_t>&) {return false;}
inline void setAeroUltraDiffuseVolume(const CUltraProbeVolume*) {}
inline bool setAeroRayShadowScene(const revcs_ray_shadows::Scene*) { return false; }
inline void activateAeroRayShadows(bool) {}
inline bool aeroRayShadowsActive() { return false; }
inline void beginAeroActorRayFrame() {}
inline bool setAeroActorRayScene(const revcs_ray_shadows::Scene*) { return false; }
inline unsigned aeroActorRayCount() { return 0u; }
inline void setAeroUltraCloudShadow(const CUltraCloudShadowState*) {}
#endif
}
#if defined(REVCS_ENABLE_DIRECTX) && !defined(REVCS_DIRECTX_IMPLEMENTATION)
inline void revcs_glBegin(GLenum mode) { if(VcsDx::active()) return VcsDx::glBegin(mode); return ::glBegin(mode); }
#define glBegin revcs_glBegin
inline void revcs_glEnd() { if(VcsDx::active()) return VcsDx::glEnd(); return ::glEnd(); }
#define glEnd revcs_glEnd
inline void revcs_glVertex2f(GLfloat x, GLfloat y) { if(VcsDx::active()) return VcsDx::glVertex2f(x,y); return ::glVertex2f(x,y); }
#define glVertex2f revcs_glVertex2f
inline void revcs_glVertex3f(GLfloat x, GLfloat y, GLfloat z) { if(VcsDx::active()) return VcsDx::glVertex3f(x,y,z); return ::glVertex3f(x,y,z); }
#define glVertex3f revcs_glVertex3f
inline void revcs_glVertex3fv(const GLfloat* p) { if(VcsDx::active()) return VcsDx::glVertex3fv(p); return ::glVertex3fv(p); }
#define glVertex3fv revcs_glVertex3fv
inline void revcs_glColor3f(GLfloat r, GLfloat g, GLfloat b) { if(VcsDx::active()) return VcsDx::glColor3f(r,g,b); return ::glColor3f(r,g,b); }
#define glColor3f revcs_glColor3f
inline void revcs_glColor3fv(const GLfloat* p) { if(VcsDx::active()) return VcsDx::glColor3fv(p); return ::glColor3fv(p); }
#define glColor3fv revcs_glColor3fv
inline void revcs_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { if(VcsDx::active()) return VcsDx::glColor4f(r,g,b,a); return ::glColor4f(r,g,b,a); }
#define glColor4f revcs_glColor4f
inline void revcs_glColor4fv(const GLfloat* p) { if(VcsDx::active()) return VcsDx::glColor4fv(p); return ::glColor4fv(p); }
#define glColor4fv revcs_glColor4fv
inline void revcs_glColor3ub(GLubyte r, GLubyte g, GLubyte b) { if(VcsDx::active()) return VcsDx::glColor3ub(r,g,b); return ::glColor3ub(r,g,b); }
#define glColor3ub revcs_glColor3ub
inline void revcs_glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { if(VcsDx::active()) return VcsDx::glColor4ub(r,g,b,a); return ::glColor4ub(r,g,b,a); }
#define glColor4ub revcs_glColor4ub
inline void revcs_glNormal3f(GLfloat x, GLfloat y, GLfloat z) { if(VcsDx::active()) return VcsDx::glNormal3f(x,y,z); return ::glNormal3f(x,y,z); }
#define glNormal3f revcs_glNormal3f
inline void revcs_glTexCoord2f(GLfloat u, GLfloat v) { if(VcsDx::active()) return VcsDx::glTexCoord2f(u,v); return ::glTexCoord2f(u,v); }
#define glTexCoord2f revcs_glTexCoord2f
inline void revcs_glTexCoord2fv(const GLfloat* uv) {
    if (VcsDx::active()) {
        revcs_glTexCoord2f(uv[0], uv[1]);
        return;
    }
    ::glTexCoord2fv(uv);
}
#define glTexCoord2fv revcs_glTexCoord2fv
inline void revcs_glTexCoord4fv(const GLfloat* p) { if(VcsDx::active()) return VcsDx::glTexCoord4fv(p); return ::glTexCoord4fv(p); }
#define glTexCoord4fv revcs_glTexCoord4fv
inline void revcs_glEnable(GLenum cap) { if(VcsDx::active()) return VcsDx::glEnable(cap); return ::glEnable(cap); }
#define glEnable revcs_glEnable
inline void revcs_glDisable(GLenum cap) { if(VcsDx::active()) return VcsDx::glDisable(cap); return ::glDisable(cap); }
#define glDisable revcs_glDisable
inline GLboolean revcs_glIsEnabled(GLenum cap) { return VcsDx::active()?VcsDx::glIsEnabled(cap): ::glIsEnabled(cap); }
#define glIsEnabled revcs_glIsEnabled
inline void revcs_glGetBooleanv(GLenum key,GLboolean* values) { if(VcsDx::active())VcsDx::glGetBooleanv(key,values);else ::glGetBooleanv(key,values); }
#define glGetBooleanv revcs_glGetBooleanv
inline void revcs_glEnableClientState(GLenum cap) { if(VcsDx::active()) return VcsDx::glEnableClientState(cap); return ::glEnableClientState(cap); }
#define glEnableClientState revcs_glEnableClientState
inline void revcs_glDisableClientState(GLenum cap) { if(VcsDx::active()) return VcsDx::glDisableClientState(cap); return ::glDisableClientState(cap); }
#define glDisableClientState revcs_glDisableClientState
inline void revcs_glClear(GLbitfield mask) { if(VcsDx::active()) return VcsDx::glClear(mask); return ::glClear(mask); }
#define glClear revcs_glClear
inline void revcs_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { if(VcsDx::active()) return VcsDx::glClearColor(r,g,b,a); return ::glClearColor(r,g,b,a); }
#define glClearColor revcs_glClearColor
inline void revcs_glClearStencil(GLint value) { if(VcsDx::active()) return VcsDx::glClearStencil(value); return ::glClearStencil(value); }
#define glClearStencil revcs_glClearStencil
inline void revcs_glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { if(VcsDx::active()) return VcsDx::glColorMask(r,g,b,a); return ::glColorMask(r,g,b,a); }
#define glColorMask revcs_glColorMask
inline void revcs_glStencilFunc(GLenum func, GLint reference, GLuint mask) { if(VcsDx::active()) return VcsDx::glStencilFunc(func,reference,mask); return ::glStencilFunc(func,reference,mask); }
#define glStencilFunc revcs_glStencilFunc
inline void revcs_glStencilMask(GLuint mask) { if(VcsDx::active()) return VcsDx::glStencilMask(mask); return ::glStencilMask(mask); }
#define glStencilMask revcs_glStencilMask
inline void revcs_glStencilOp(GLenum fail, GLenum depthFail, GLenum depthPass) { if(VcsDx::active()) return VcsDx::glStencilOp(fail,depthFail,depthPass); return ::glStencilOp(fail,depthFail,depthPass); }
#define glStencilOp revcs_glStencilOp
inline void revcs_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { if(VcsDx::active()) return VcsDx::glViewport(x,y,w,h); return ::glViewport(x,y,w,h); }
#define glViewport revcs_glViewport
inline void revcs_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { if(VcsDx::active()) return VcsDx::glScissor(x,y,w,h); return ::glScissor(x,y,w,h); }
#define glScissor revcs_glScissor
inline void revcs_glMatrixMode(GLenum mode) { if(VcsDx::active()) return VcsDx::glMatrixMode(mode); return ::glMatrixMode(mode); }
#define glMatrixMode revcs_glMatrixMode
inline void revcs_glLoadIdentity() { if(VcsDx::active()) return VcsDx::glLoadIdentity(); return ::glLoadIdentity(); }
#define glLoadIdentity revcs_glLoadIdentity
inline void revcs_glLoadMatrixf(const GLfloat* p){if(VcsDx::active())return VcsDx::glLoadMatrixf(p);::glLoadMatrixf(p);}
#define glLoadMatrixf revcs_glLoadMatrixf
inline void revcs_glLoadMatrixd(const GLdouble* p) { if(VcsDx::active()) return VcsDx::glLoadMatrixd(p); return ::glLoadMatrixd(p); }
#define glLoadMatrixd revcs_glLoadMatrixd
inline void revcs_glMultMatrixf(const GLfloat* p) { if(VcsDx::active()) return VcsDx::glMultMatrixf(p); return ::glMultMatrixf(p); }
#define glMultMatrixf revcs_glMultMatrixf
inline void revcs_glPushMatrix() { if(VcsDx::active()) return VcsDx::glPushMatrix(); return ::glPushMatrix(); }
#define glPushMatrix revcs_glPushMatrix
inline void revcs_glPopMatrix() { if(VcsDx::active()) return VcsDx::glPopMatrix(); return ::glPopMatrix(); }
#define glPopMatrix revcs_glPopMatrix
inline void revcs_glTranslatef(GLfloat x, GLfloat y, GLfloat z) { if(VcsDx::active()) return VcsDx::glTranslatef(x,y,z); return ::glTranslatef(x,y,z); }
#define glTranslatef revcs_glTranslatef
inline void revcs_glScalef(GLfloat x, GLfloat y, GLfloat z) { if(VcsDx::active()) return VcsDx::glScalef(x,y,z); return ::glScalef(x,y,z); }
#define glScalef revcs_glScalef
inline void revcs_glRotatef(GLfloat a, GLfloat x, GLfloat y, GLfloat z) { if(VcsDx::active()) return VcsDx::glRotatef(a,x,y,z); return ::glRotatef(a,x,y,z); }
#define glRotatef revcs_glRotatef
inline void revcs_glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) { if(VcsDx::active()) return VcsDx::glOrtho(l,r,b,t,n,f); return ::glOrtho(l,r,b,t,n,f); }
#define glOrtho revcs_glOrtho
inline void revcs_glPushAttrib(GLbitfield mask) { if(VcsDx::active()) return VcsDx::glPushAttrib(mask); return ::glPushAttrib(mask); }
#define glPushAttrib revcs_glPushAttrib
inline void revcs_glPopAttrib() { if(VcsDx::active()) return VcsDx::glPopAttrib(); return ::glPopAttrib(); }
#define glPopAttrib revcs_glPopAttrib
inline void revcs_glPushClientAttrib(GLbitfield mask) { if(VcsDx::active()) return VcsDx::glPushClientAttrib(mask); return ::glPushClientAttrib(mask); }
#define glPushClientAttrib revcs_glPushClientAttrib
inline void revcs_glPopClientAttrib() { if(VcsDx::active()) return VcsDx::glPopClientAttrib(); return ::glPopClientAttrib(); }
#define glPopClientAttrib revcs_glPopClientAttrib
inline void revcs_glGetIntegerv(GLenum key, GLint* p) { if(VcsDx::active()) return VcsDx::glGetIntegerv(key,p); return ::glGetIntegerv(key,p); }
#define glGetIntegerv revcs_glGetIntegerv
inline void revcs_glGetFloatv(GLenum key, GLfloat* p) { if(VcsDx::active()) return VcsDx::glGetFloatv(key,p); return ::glGetFloatv(key,p); }
#define glGetFloatv revcs_glGetFloatv
inline void revcs_glGetDoublev(GLenum key, GLdouble* p) { if(VcsDx::active()) return VcsDx::glGetDoublev(key,p); return ::glGetDoublev(key,p); }
#define glGetDoublev revcs_glGetDoublev
inline void revcs_glGetTexEnviv(GLenum target, GLenum key, GLint* p) { if(VcsDx::active()) return VcsDx::glGetTexEnviv(target,key,p); return ::glGetTexEnviv(target,key,p); }
#define glGetTexEnviv revcs_glGetTexEnviv
inline void revcs_glGetTexLevelParameteriv(GLenum target,GLint level,GLenum key,GLint* value) { if(VcsDx::active()) return VcsDx::glGetTexLevelParameteriv(target,level,key,value); return ::glGetTexLevelParameteriv(target,level,key,value); }
#define glGetTexLevelParameteriv revcs_glGetTexLevelParameteriv
inline void revcs_glGetTexParameteriv(GLenum target,GLenum key,GLint* value) { if(VcsDx::active()) return VcsDx::glGetTexParameteriv(target,key,value); return ::glGetTexParameteriv(target,key,value); }
#define glGetTexParameteriv revcs_glGetTexParameteriv
inline GLenum revcs_glGetError() { if(VcsDx::active()) return VcsDx::glGetError(); return ::glGetError(); }
#define glGetError revcs_glGetError
inline GLboolean revcs_glIsTexture(GLuint texture){return VcsDx::active()?VcsDx::glIsTexture(texture): ::glIsTexture(texture);}
#define glIsTexture revcs_glIsTexture
inline void revcs_glGenTextures(GLsizei n, GLuint* p) { if(VcsDx::active()) return VcsDx::glGenTextures(n,p); return ::glGenTextures(n,p); }
#define glGenTextures revcs_glGenTextures
inline void revcs_glDeleteTextures(GLsizei n, const GLuint* p) { if(VcsDx::active()) return VcsDx::glDeleteTextures(n,p); return ::glDeleteTextures(n,p); }
#define glDeleteTextures revcs_glDeleteTextures
inline void revcs_glBindTexture(GLenum target, GLuint id) { if(VcsDx::active()) return VcsDx::glBindTexture(target,id); return ::glBindTexture(target,id); }
#define glBindTexture revcs_glBindTexture
inline void revcs_glTexParameteri(GLenum target, GLenum key, GLint value) { if(VcsDx::active()) return VcsDx::glTexParameteri(target,key,value); return ::glTexParameteri(target,key,value); }
#define glTexParameteri revcs_glTexParameteri
inline void revcs_glTexEnvi(GLenum target, GLenum key, GLint value) { if(VcsDx::active()) return VcsDx::glTexEnvi(target,key,value); return ::glTexEnvi(target,key,value); }
#define glTexEnvi revcs_glTexEnvi
inline void revcs_glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const GLvoid* pixels) { if(VcsDx::active()) return VcsDx::glTexImage2D(target,level,internal,w,h,border,format,type,pixels); return ::glTexImage2D(target,level,internal,w,h,border,format,type,pixels); }
#define glTexImage2D revcs_glTexImage2D
inline void revcs_glTexSubImage2D(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const GLvoid* pixels) { if(VcsDx::active()) return VcsDx::glTexSubImage2D(target,level,x,y,w,h,format,type,pixels); return ::glTexSubImage2D(target,level,x,y,w,h,format,type,pixels); }
#define glTexSubImage2D revcs_glTexSubImage2D
inline void revcs_glPixelStorei(GLenum key, GLint value) { if(VcsDx::active()) return VcsDx::glPixelStorei(key,value); return ::glPixelStorei(key,value); }
#define glPixelStorei revcs_glPixelStorei
inline void revcs_glVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glVertexPointer(size,type,stride,p); return ::glVertexPointer(size,type,stride,p); }
#define glVertexPointer revcs_glVertexPointer
inline void revcs_glColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glColorPointer(size,type,stride,p); return ::glColorPointer(size,type,stride,p); }
#define glColorPointer revcs_glColorPointer
inline void revcs_glNormalPointer(GLenum type, GLsizei stride, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glNormalPointer(type,stride,p); return ::glNormalPointer(type,stride,p); }
#define glNormalPointer revcs_glNormalPointer
inline void revcs_glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glTexCoordPointer(size,type,stride,p); return ::glTexCoordPointer(size,type,stride,p); }
#define glTexCoordPointer revcs_glTexCoordPointer
inline void revcs_glDrawArrays(GLenum mode, GLint first, GLsizei count) { if(VcsDx::active()) return VcsDx::glDrawArrays(mode,first,count); return ::glDrawArrays(mode,first,count); }
#define glDrawArrays revcs_glDrawArrays
inline void revcs_glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid* indices) { if(VcsDx::active()) return VcsDx::glDrawElements(mode,count,type,indices); return ::glDrawElements(mode,count,type,indices); }
#define glDrawElements revcs_glDrawElements
inline void revcs_glDepthFunc(GLenum value) { if(VcsDx::active()) return VcsDx::glDepthFunc(value); return ::glDepthFunc(value); }
#define glDepthFunc revcs_glDepthFunc
inline void revcs_glDepthMask(GLboolean value) { if(VcsDx::active()) return VcsDx::glDepthMask(value); return ::glDepthMask(value); }
#define glDepthMask revcs_glDepthMask
inline void revcs_glBlendFunc(GLenum src, GLenum dst) { if(VcsDx::active()) return VcsDx::glBlendFunc(src,dst); return ::glBlendFunc(src,dst); }
#define glBlendFunc revcs_glBlendFunc
inline void revcs_glAlphaFunc(GLenum func, GLclampf ref) { if(VcsDx::active()) return VcsDx::glAlphaFunc(func,ref); return ::glAlphaFunc(func,ref); }
#define glAlphaFunc revcs_glAlphaFunc
inline void revcs_glPolygonMode(GLenum face, GLenum mode) { if(VcsDx::active()) return VcsDx::glPolygonMode(face,mode); return ::glPolygonMode(face,mode); }
#define glPolygonMode revcs_glPolygonMode
inline void revcs_glPolygonOffset(GLfloat factor, GLfloat units) { if(VcsDx::active()) return VcsDx::glPolygonOffset(factor,units); return ::glPolygonOffset(factor,units); }
#define glPolygonOffset revcs_glPolygonOffset
inline void revcs_glCullFace(GLenum face) { if(VcsDx::active()) return VcsDx::glCullFace(face); return ::glCullFace(face); }
#define glCullFace revcs_glCullFace
inline void revcs_glFrontFace(GLenum winding) { if(VcsDx::active()) return VcsDx::glFrontFace(winding); return ::glFrontFace(winding); }
#define glFrontFace revcs_glFrontFace
inline void revcs_glLineWidth(GLfloat value) { if(VcsDx::active()) return VcsDx::glLineWidth(value); return ::glLineWidth(value); }
#define glLineWidth revcs_glLineWidth
inline void revcs_glPointSize(GLfloat value) { if(VcsDx::active()) return VcsDx::glPointSize(value); return ::glPointSize(value); }
#define glPointSize revcs_glPointSize
inline void revcs_glShadeModel(GLenum value) { if(VcsDx::active()) return VcsDx::glShadeModel(value); return ::glShadeModel(value); }
#define glShadeModel revcs_glShadeModel
inline void revcs_glHint(GLenum target, GLenum mode) { if(VcsDx::active()) return VcsDx::glHint(target,mode); return ::glHint(target,mode); }
#define glHint revcs_glHint
inline void revcs_glFogf(GLenum key, GLfloat value) { if(VcsDx::active()) return VcsDx::glFogf(key,value); return ::glFogf(key,value); }
#define glFogf revcs_glFogf
inline void revcs_glFogi(GLenum key, GLint value) { if(VcsDx::active()) return VcsDx::glFogi(key,value); return ::glFogi(key,value); }
#define glFogi revcs_glFogi
inline void revcs_glFogfv(GLenum key, const GLfloat* p) { if(VcsDx::active()) return VcsDx::glFogfv(key,p); return ::glFogfv(key,p); }
#define glFogfv revcs_glFogfv
inline void revcs_glLightModelfv(GLenum key, const GLfloat* p) { if(VcsDx::active()) return VcsDx::glLightModelfv(key,p); return ::glLightModelfv(key,p); }
#define glLightModelfv revcs_glLightModelfv
inline void revcs_glLightfv(GLenum light, GLenum key, const GLfloat* p) { if(VcsDx::active()) return VcsDx::glLightfv(light,key,p); return ::glLightfv(light,key,p); }
#define glLightfv revcs_glLightfv
inline void revcs_glMaterialf(GLenum face, GLenum key, GLfloat value) { if(VcsDx::active()) return VcsDx::glMaterialf(face,key,value); return ::glMaterialf(face,key,value); }
#define glMaterialf revcs_glMaterialf
inline void revcs_glMaterialfv(GLenum face, GLenum key, const GLfloat* p) { if(VcsDx::active()) return VcsDx::glMaterialfv(face,key,p); return ::glMaterialfv(face,key,p); }
#define glMaterialfv revcs_glMaterialfv
inline void revcs_glColorMaterial(GLenum face, GLenum mode) { if(VcsDx::active()) return VcsDx::glColorMaterial(face,mode); return ::glColorMaterial(face,mode); }
#define glColorMaterial revcs_glColorMaterial
inline GLuint revcs_glGenLists(GLsizei range) { if(VcsDx::active()) return VcsDx::glGenLists(range); return ::glGenLists(range); }
#define glGenLists revcs_glGenLists
inline void revcs_glDeleteLists(GLuint list, GLsizei range) { if(VcsDx::active()) return VcsDx::glDeleteLists(list,range); return ::glDeleteLists(list,range); }
#define glDeleteLists revcs_glDeleteLists
inline void revcs_glListBase(GLuint base) { if(VcsDx::active()) return VcsDx::glListBase(base); return ::glListBase(base); }
#define glListBase revcs_glListBase
inline void revcs_glCallLists(GLsizei n, GLenum type, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glCallLists(n,type,p); return ::glCallLists(n,type,p); }
#define glCallLists revcs_glCallLists
inline void revcs_glRasterPos2f(GLfloat x, GLfloat y) { if(VcsDx::active()) return VcsDx::glRasterPos2f(x,y); return ::glRasterPos2f(x,y); }
#define glRasterPos2f revcs_glRasterPos2f
inline void revcs_glRasterPos2i(GLint x, GLint y) { if(VcsDx::active()) return VcsDx::glRasterPos2i(x,y); return ::glRasterPos2i(x,y); }
#define glRasterPos2i revcs_glRasterPos2i
inline void revcs_glDrawPixels(GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid* p) { if(VcsDx::active()) return VcsDx::glDrawPixels(w,h,format,type,p); return ::glDrawPixels(w,h,format,type,p); }
#define glDrawPixels revcs_glDrawPixels
inline void revcs_glFlush() { if(VcsDx::active()) return VcsDx::glFlush(); return ::glFlush(); }
#define glFlush revcs_glFlush
inline void revcs_glFinish() { if(VcsDx::active()) return VcsDx::glFinish(); return ::glFinish(); }
#define glFinish revcs_glFinish
inline HGLRC revcs_wglCreateContext(HDC dc) { if(VcsDx::requested()) return VcsDx::wglCreateContext(dc); return ::wglCreateContext(dc); }
#define wglCreateContext revcs_wglCreateContext
inline BOOL revcs_wglDeleteContext(HGLRC context) { if(VcsDx::active()) return VcsDx::wglDeleteContext(context); return ::wglDeleteContext(context); }
#define wglDeleteContext revcs_wglDeleteContext
inline BOOL revcs_wglMakeCurrent(HDC dc, HGLRC context) { if(VcsDx::active()) return VcsDx::wglMakeCurrent(dc,context); return ::wglMakeCurrent(dc,context); }
#define wglMakeCurrent revcs_wglMakeCurrent
inline HGLRC revcs_wglGetCurrentContext() { if(VcsDx::active()) return VcsDx::wglGetCurrentContext(); return ::wglGetCurrentContext(); }
#define wglGetCurrentContext revcs_wglGetCurrentContext
inline HDC revcs_wglGetCurrentDC() { if(VcsDx::active()) return VcsDx::wglGetCurrentDC(); return ::wglGetCurrentDC(); }
#define wglGetCurrentDC revcs_wglGetCurrentDC
inline BOOL revcs_wglUseFontBitmapsW(HDC dc, DWORD first, DWORD count, DWORD base) { if(VcsDx::active()) return VcsDx::wglUseFontBitmapsW(dc,first,count,base); return ::wglUseFontBitmapsW(dc,first,count,base); }
#define wglUseFontBitmapsW revcs_wglUseFontBitmapsW
inline BOOL VcsSwapBuffers(HDC dc) { return VcsDx::active()?VcsDx::present(dc) : ::SwapBuffers(dc); }
#define SwapBuffers VcsSwapBuffers
#endif
