// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <chrono>
#include <iomanip>
#include <sstream>
#define REVCS_DIRECTX_IMPLEMENTATION
#include "DirectX.h"
#include "ShaderProfile.h"
#include "DirectxDepth.h"
#include "WeaponFinishDraw.h"
#include "UltraLowParticle.h"
#include "src/extras/DebugGraphics.h"
#include "NeoShader.h"
#include "VehicleEnvironment.h"
#include "UltraProbe.h"
#include "UltraCloudShadow.h"
#include "src/renderer/effects/ScreenDroplets.h"
#include "UltraDropletGeometry.h"
#include "LensGeometry.h"
#include "src/textures/Texture.h"
#include "TextureUpload.h"
#include "HeatHaze.h"
#include "Underwater.h"
#include "PSPLighting.h"
#include "PSPTextureLOD.h"
#include "PS2CloudShader.h"
#include "src/shaders/AeroWaterDx.h"
#include "src/shaders/AeroUltrahighDx.h"
#include "src/shaders/PSPDX.h"
#include "src/shaders/PS2Dx.h"
#include "src/shaders/PS2PostfxDx.h"
#include "src/shaders/FxaaDx.h"
#include "src/shaders/UltraDropletDx.h"
#include "src/shaders/Directx9ShaderSource.h"
#include <d3d9.h>
#include "Directx11Device.h"
#include "Directx11Particles.h"
#include "Directx11Moon.h"
#include "AeroShadowDx.h"
#include "UltraTemporalDx.h"
#include "DLSSDX11.h"
#include "ActorRayShadows.h"
#include "DLSSNRDX11.h"
#include "Directx11Volume.h"
#include "Directx11VolumeAPI.h"
#include "AeroMaterialLights.h"
#include "AeroClusterBufferDX11.h"
#include <d3dcompiler.h>
#include "D3dCompiler.h"
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <climits>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include <stdexcept>

namespace VcsDx {
namespace {
template<class T> void release(T*& p) { if(p) p->Release(); p=nullptr; }
using Matrix=std::array<float,16>;
Matrix identity() { return {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}; }
Matrix multiply(const Matrix& a,const Matrix& b) {
    Matrix r{};
    for(int c=0;c<4;++c) for(int row=0;row<4;++row)
        for(int k=0;k<4;++k) r[c*4+row]+=a[k*4+row]*b[c*4+k];
    return r;
}
struct Vertex { float x=0,y=0,z=0,nx=0,ny=0,nz=1; DWORD color=0xffffffff; float u=0,v=0,u1=0,v1=0; };
constexpr DWORD vertexFormat=D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX2;
struct Pointer { GLint size=0; GLenum type=GL_FLOAT; GLsizei stride=0; const unsigned char* data=nullptr; };
struct Client { Pointer position,color,normal,uv; std::set<GLenum> enabled; int alignment=4,rowLength=0; } client;
struct State {
    std::set<GLenum> enabled;
    GLenum matrixMode=GL_MODELVIEW,depthFunc=GL_LESS,src=GL_ONE,dst=GL_ZERO,alphaFunc=GL_ALWAYS;
    GLenum polygon=GL_FILL,cull=GL_BACK,frontFace=GL_CCW,shade=GL_SMOOTH,texEnv=GL_MODULATE,fogMode=GL_EXP;
    GLenum stencilFunc=GL_ALWAYS,stencilFail=GL_KEEP,stencilDepthFail=GL_KEEP,stencilDepthPass=GL_KEEP;
    GLuint stencilReadMask=~0u,stencilWriteMask=~0u;
    GLint stencilReference=0,stencilClear=0;
    std::array<bool,4> colorWrite{true,true,true,true};
    bool worldCutout=false;
    bool depthWrite=true; float alphaRef=0,point=1,line=1,offset=0,offsetFactor=0,fogStart=0,fogEnd=1;
    std::array<int,4> viewport{0,0,1,1},scissor{0,0,1,1};
    std::array<float,4> clear{0,0,0,0},fog{0,0,0,0},ambient{.2f,.2f,.2f,1},lightDiffuse{1,1,1,1},lightPosition{0,0,1,0};
    // Four-coordinate arrays contain the base and secondary UV sets.
    std::array<float,4> textureCoordinate{0,0,0,1};
    GLuint texture=0,listBase=0; Vertex vertex; float rasterX=0,rasterY=0,rasterZ=0;
} state;
struct Texture {
    bool bound=false;
    Dx11Texture native11;
    IDirect3DTexture9* object=nullptr;
    GLint minFilter=GL_LINEAR,magFilter=GL_LINEAR,wrapS=GL_REPEAT,wrapT=GL_REPEAT;
    GLint maximumLevel=0;
};
D3DTEXTUREFILTERTYPE textureMinificationFilter(const Texture& texture) {
    return texture.minFilter==GL_NEAREST||texture.minFilter==GL_NEAREST_MIPMAP_NEAREST||
        texture.minFilter==GL_NEAREST_MIPMAP_LINEAR?D3DTEXF_POINT:D3DTEXF_LINEAR;
}
D3DTEXTUREFILTERTYPE textureMipFilter(const Texture& texture) {
    if(!texture.object||texture.object->GetLevelCount()<=1)return D3DTEXF_NONE;
    if(texture.minFilter==GL_NEAREST_MIPMAP_NEAREST||texture.minFilter==GL_LINEAR_MIPMAP_NEAREST)
        return D3DTEXF_POINT;
    if(texture.minFilter==GL_NEAREST_MIPMAP_LINEAR||texture.minFilter==GL_LINEAR_MIPMAP_LINEAR)
        return D3DTEXF_LINEAR;
    return D3DTEXF_NONE;
}
struct Glyph { GLuint texture=0; int width=0,height=0,advance=0,originX=0,originY=0; };
struct Shader {
    IDirect3DVertexShader9* vertex=nullptr;
    IDirect3DPixelShader9* pixel=nullptr;
    bool attempted=false,psp=false,ps2=false,neo=false;
};
Shader neoShader;
Shader weaponFinishShader;
IDirect3D9* api=nullptr;
IDirect3DDevice9* device=nullptr;
IDirect3DVertexBuffer9* vertices9=nullptr;
constexpr UINT vertexCapacity9=32768;
UINT firstVertex9=0;
bool triedVertexBuffer9=false;

void releaseVertices9() {
    if(vertices9) device->SetStreamSource(0,nullptr,0,0);
    release(vertices9);
    firstVertex9=0;
    triedVertexBuffer9=false;
}
IDirect3DTexture9* blurHistory=nullptr;
bool blurHistoryReady=false;
IDirect3DTexture9* screenDropletCapture=nullptr;
IDirect3DTexture9* screenDropletMask=nullptr;
IDirect3DTexture9* screenDropletGlow=nullptr;
IDirect3DPixelShader9* screenDropletUltraShader=nullptr;
bool screenDropletUltraAttempted=false;
CScreenDropletPlayback screenDropletPlayback;
CUnderwaterFrame underwaterFrame;
IDirect3DTexture9* refractionScene9=nullptr;
IDirect3DPixelShader9* underwaterRippleShader=nullptr;
std::array<IDirect3DTexture9*,4> ps2PostEffectsTextures{};
IDirect3DPixelShader9* ps2PostEffectsShader=nullptr;
void releasePs2PostEffects() {
    for(auto& texture:ps2PostEffectsTextures)release(texture);
    release(ps2PostEffectsShader);
}
void releaseRefraction9() {
    release(refractionScene9);release(underwaterRippleShader);
}
D3DCAPS9 deviceCapabilities{};
CGraphicsQualitySettings graphicsQuality;
bool graphicsQualityTarget=false;
IDirect3DTexture9* fxaaSceneTexture=nullptr;
IDirect3DPixelShader9* fxaaPixelShader=nullptr;
void releaseFxaa() {release(fxaaSceneTexture);release(fxaaPixelShader);}
D3DPRESENT_PARAMETERS presentParameters{};
bool presentationIntervalChanged=false;
HWND window=nullptr;
HDC currentDeviceContext=nullptr;
int chosen=0;
bool current=false,inScene=false;
GLenum lastError=GL_NO_ERROR,primitive=GL_TRIANGLES;
std::string diagnostic;
std::string startupDiagnostic;
std::vector<Vertex> vertices,expanded;
struct SavedAttributes { GLbitfield mask; State value; };
std::vector<SavedAttributes> attributes;
std::vector<Client> clients;
std::array<std::vector<Matrix>,3> matrices;
std::map<GLuint,Texture> textures;
std::map<GLuint,Glyph> glyphs;
std::array<Shader,5> aeroMaterials;
std::array<Shader,2> pspShaders;
std::array<Shader,3> ps2Shaders;
std::array<Shader,3> waterShaders;
Shader* aeroWaterShader=&waterShaders.front();
Shader aeroUltraHighShader;
Shader ps2CloudShader;
constexpr size_t ultraLowMaterialCount=size_t(eUltraLowParticleMaterial::SwimSplash)+1;
std::array<IDirect3DPixelShader9*,ultraLowMaterialCount> ultraLowParticleShaders{};
std::array<bool,ultraLowMaterialCount> ultraLowParticleAttempted{};
Shader* ps2CloudPreviousSurface=nullptr;
bool ps2CloudPreviousUsesTexture=false;
GLuint ps2CloudPreviousDualTexture=0;
bool ps2CloudActive=false;
IDirect3DTexture9* waterReactionTexture=nullptr;
GLuint waterSpectrumTexture=0,waterPlanarTexture=0,waterEnvironmentTexture=0;
std::array<float,20> waterPlanarConstants{};
std::array<float,48> aeroWaterConstants{};
Shader* surface=nullptr;
bool surfaceUsesTexture=false;
eShaderKind surfaceKind11=eShaderKind::Generic;
bool surfaceVcs11=false;
std::array<float,140> constants{};
GLuint surfaceDualTexture=0;
GLuint environmentTexture=0;
IDirect3DSurface9* environmentDepth=nullptr;
D3DFORMAT environmentDepthFormat=D3DFMT_UNKNOWN;
IDirect3DSurface9* environmentPreviousColor=nullptr;
IDirect3DSurface9* environmentPreviousDepth=nullptr;
D3DVIEWPORT9 environmentPreviousViewport{};
int environmentFaceSize=0;
int renderTargetWidth=0,renderTargetHeight=0;
bool environmentCaptureActive=false;
GLuint nextTexture=1,nextList=1;
D3DFORMAT currentDepthFormat() {
    if(direct3D11())return D3DFMT_D24S8;
    return environmentCaptureActive?environmentDepthFormat:presentParameters.AutoDepthStencilFormat;
}
int currentDepthBits() {
    const auto format=currentDepthFormat();
    return format==D3DFMT_D16?16:(format==D3DFMT_D24S8||format==D3DFMT_D24X8)?24:0;
}
D3DFORMAT nativeDepthFormat(DirectXDepthFormat format) {
    switch(format) {
    case DirectXDepthFormat::Depth24Stencil8:return D3DFMT_D24S8;
    case DirectXDepthFormat::Depth24:return D3DFMT_D24X8;
    case DirectXDepthFormat::Depth16:return D3DFMT_D16;
    }
    return D3DFMT_UNKNOWN;
}
bool currentDepthHasStencil() {
    const auto format=currentDepthFormat();
    for(const auto candidate:DirectXDepthFormats)
        if(nativeDepthFormat(candidate)==format)return DirectXDepthHasStencil(candidate);
    return false;
}
HGLRC contextHandle();
Matrix& matrix() { return matrices[state.matrixMode==GL_PROJECTION?1:state.matrixMode==GL_TEXTURE?2:0].back(); }
bool enabled(GLenum cap) { return state.enabled.count(cap)!=0; }
DWORD bits(float value) { DWORD r; std::memcpy(&r,&value,4);return r; }
DWORD color(float r,float g,float b,float a=1) {
    auto byte=[](float x){return DWORD(std::clamp(x,0.f,1.f)*255.f+.5f);};
    return D3DCOLOR_ARGB(byte(a),byte(r),byte(g),byte(b));
}
D3DCMPFUNC comparison(GLenum v) { return D3DCMPFUNC(D3DCMP_NEVER+std::clamp(int(v)-int(GL_NEVER),0,7)); }
D3DSTENCILOP stencilOperation(GLenum operation) {
    switch(operation) {
    case GL_ZERO:return D3DSTENCILOP_ZERO;
    case GL_REPLACE:return D3DSTENCILOP_REPLACE;
    case GL_INCR:return D3DSTENCILOP_INCRSAT;
    case GL_DECR:return D3DSTENCILOP_DECRSAT;
    case GL_INVERT:return D3DSTENCILOP_INVERT;
    default:return D3DSTENCILOP_KEEP;
    }
}
bool validStencilOperation(GLenum operation) {
    return operation==GL_KEEP||operation==GL_ZERO||operation==GL_REPLACE||
        operation==GL_INCR||operation==GL_DECR||operation==GL_INVERT;
}
D3DCULL cullMode(GLenum face,GLenum frontFace) {
    // The Direct3D viewport reverses the OpenGL window Y direction.
    const bool clockwise=(face==GL_FRONT)==(frontFace==GL_CCW);
    return clockwise?D3DCULL_CW:D3DCULL_CCW;
}
D3DBLEND blend(GLenum v) {
    switch(v) {case GL_ZERO:return D3DBLEND_ZERO;case GL_ONE:return D3DBLEND_ONE;
    case GL_SRC_ALPHA:return D3DBLEND_SRCALPHA;case GL_ONE_MINUS_SRC_ALPHA:return D3DBLEND_INVSRCALPHA;
    case GL_DST_ALPHA:return D3DBLEND_DESTALPHA;case GL_ONE_MINUS_DST_ALPHA:return D3DBLEND_INVDESTALPHA;
    case GL_SRC_COLOR:return D3DBLEND_SRCCOLOR;case GL_ONE_MINUS_SRC_COLOR:return D3DBLEND_INVSRCCOLOR;
    case GL_DST_COLOR:return D3DBLEND_DESTCOLOR;case GL_ONE_MINUS_DST_COLOR:return D3DBLEND_INVDESTCOLOR;
    default:return D3DBLEND_ONE;}
}
void check(HRESULT hr,const char* operation) {
    if(FAILED(hr)) { diagnostic=std::string(operation)+" failed (HRESULT "+std::to_string(static_cast<unsigned long>(hr))+")"; throw std::runtime_error(diagnostic); }
}

size_t textureRowBytes(int width,GLenum format) {
    const size_t alignment=std::max(1,client.alignment);
    const size_t pixels=client.rowLength>0?client.rowLength:width;
    const size_t bytes=pixels*(format==GL_RGB?3u:4u);
    return (bytes+alignment-1)/alignment*alignment;
}

void copyTextureRows(uint8_t* destination,int pitch,GLenum destinationFormat,
    const void* pixels,GLenum format,int width,int height) {
    const size_t stride=textureRowBytes(width,format);
    const int channels=format==GL_RGB?3:4;
    const bool swapRedBlue=(format==GL_BGRA_EXT)!=(destinationFormat==GL_BGRA_EXT);
    for(int y=0;y<height;++y) {
        auto* row=destination+std::ptrdiff_t(y)*pitch;
        if(!pixels) {
            std::memset(row,0,size_t(width)*4);
            continue;
        }
        const auto* source=static_cast<const uint8_t*>(pixels)+size_t(y)*stride;
        if(format==destinationFormat) {
            std::memcpy(row,source,size_t(width)*4);
            continue;
        }
        for(int x=0;x<width;++x) {
            row[0]=source[swapRedBlue?2:0];
            row[1]=source[1];
            row[2]=source[swapRedBlue?0:2];
            row[3]=channels==4?source[3]:255;
            row+=4;
            source+=channels;
        }
    }
}

#include "Directx11Draw.h"
#include "Directx11Filters.h"
#include "Directx11Lens.h"
HGLRC contextHandle() {
    return dx11.device?reinterpret_cast<HGLRC>(dx11.device.Get()):reinterpret_cast<HGLRC>(device);
}
void endScene() { if(dx11.device){inScene=false;return;} if(inScene) {device->EndScene();inScene=false;} }
bool ready() {
    if(dx11.device)return ready11();
    if(!device) return false;
    HRESULT hr=device->TestCooperativeLevel();
    if(hr==D3DERR_DEVICELOST) return false;
    RECT rect{};GetClientRect(window,&rect);
    const UINT w=UINT(std::max(1L,rect.right)),h=UINT(std::max(1L,rect.bottom));
    if(hr==D3DERR_DEVICENOTRESET||w!=presentParameters.BackBufferWidth||h!=presentParameters.BackBufferHeight||
        presentationIntervalChanged) {
        endScene();
        releaseVertices9();
        device->SetTexture(0,nullptr);
        device->SetTexture(1,nullptr);
        releaseVehicleEnvironmentCapture();
        releaseAuxiliaryEnvironmentTargets();
        releaseAeroShadows9();
        release(blurHistory);blurHistoryReady=false;
        release(screenDropletCapture);
        releaseRefraction9();
        releasePs2PostEffects();
        releaseFxaa();
        presentParameters.BackBufferWidth=w;presentParameters.BackBufferHeight=h;
        // Authored textures use D3DPOOL_MANAGED; release live render targets before Reset.
        hr=device->Reset(&presentParameters);
        if(hr==D3DERR_DEVICELOST) return false;
        check(hr,"Direct3D Reset");
        presentationIntervalChanged=false;
    } else check(hr,"Direct3D device status");
    if(!inScene) {check(device->BeginScene(),"Direct3D BeginScene");inScene=true;}
    return true;
}
Matrix projection() {
    Matrix p=matrices[1].back();
    // OpenGL clip Z [-W,W] -> Direct3D [0,W], plus the D3D9 pixel-center correction.
    for(int col=0;col<4;++col) {
        p[col*4+2]=(p[col*4+2]+p[col*4+3])*.5f;
        p[col*4]-=p[col*4+3]/float(std::max(1,state.viewport[2]));
        p[col*4+1]+=p[col*4+3]/float(std::max(1,state.viewport[3]));
    }
    return p;
}
void applyState() {
    const auto& v=state.viewport;
    const int bw=renderTargetWidth?renderTargetWidth:int(presentParameters.BackBufferWidth);
    const int bh=renderTargetHeight?renderTargetHeight:int(presentParameters.BackBufferHeight);
    const int left=std::clamp(v[0],0,bw-1),top=std::clamp(bh-v[1]-v[3],0,bh-1);
    D3DVIEWPORT9 viewport{DWORD(left),DWORD(top),DWORD(std::clamp(v[2],1,bw-left)),DWORD(std::clamp(v[3],1,bh-top)),0,1};
    device->SetViewport(&viewport);
    RECT scissor{std::clamp(state.scissor[0],0,bw),std::clamp(bh-state.scissor[1]-state.scissor[3],0,bh),
        std::clamp(state.scissor[0]+state.scissor[2],0,bw),std::clamp(bh-state.scissor[1],0,bh)};
    device->SetScissorRect(&scissor);
    auto rs=[](D3DRENDERSTATETYPE k,DWORD value){device->SetRenderState(k,value);};
    rs(D3DRS_MULTISAMPLEANTIALIAS,enabled(0x809D));
    rs(D3DRS_SCISSORTESTENABLE,enabled(GL_SCISSOR_TEST));
    rs(D3DRS_ZENABLE,enabled(GL_DEPTH_TEST));rs(D3DRS_ZWRITEENABLE,state.depthWrite);rs(D3DRS_ZFUNC,comparison(state.depthFunc));
    rs(D3DRS_COLORWRITEENABLE,(state.colorWrite[0]?D3DCOLORWRITEENABLE_RED:0)|
        (state.colorWrite[1]?D3DCOLORWRITEENABLE_GREEN:0)|
        (state.colorWrite[2]?D3DCOLORWRITEENABLE_BLUE:0)|
        (state.colorWrite[3]?D3DCOLORWRITEENABLE_ALPHA:0));
    rs(D3DRS_STENCILENABLE,enabled(GL_STENCIL_TEST)&&currentDepthHasStencil());
    rs(D3DRS_TWOSIDEDSTENCILMODE,FALSE);
    rs(D3DRS_STENCILFUNC,comparison(state.stencilFunc));
    rs(D3DRS_STENCILREF,DWORD(std::clamp(state.stencilReference,0,255)));
    rs(D3DRS_STENCILMASK,state.stencilReadMask);
    rs(D3DRS_STENCILWRITEMASK,state.stencilWriteMask);
    rs(D3DRS_STENCILFAIL,stencilOperation(state.stencilFail));
    rs(D3DRS_STENCILZFAIL,stencilOperation(state.stencilDepthFail));
    rs(D3DRS_STENCILPASS,stencilOperation(state.stencilDepthPass));
    rs(D3DRS_ALPHABLENDENABLE,enabled(GL_BLEND));rs(D3DRS_SRCBLEND,blend(state.src));rs(D3DRS_DESTBLEND,blend(state.dst));
    rs(D3DRS_ALPHATESTENABLE,enabled(GL_ALPHA_TEST));rs(D3DRS_ALPHAFUNC,comparison(state.alphaFunc));rs(D3DRS_ALPHAREF,DWORD(std::clamp(state.alphaRef,0.f,1.f)*255.f));
    rs(D3DRS_CULLMODE,enabled(GL_CULL_FACE)?cullMode(state.cull,state.frontFace):D3DCULL_NONE);
    rs(D3DRS_FILLMODE,state.polygon==GL_LINE?D3DFILL_WIREFRAME:state.polygon==GL_POINT?D3DFILL_POINT:D3DFILL_SOLID);
    rs(D3DRS_SHADEMODE,state.shade==GL_FLAT?D3DSHADE_FLAT:D3DSHADE_GOURAUD);
    rs(D3DRS_POINTSIZE,bits(state.point));
    rs(D3DRS_DEPTHBIAS,bits(enabled(GL_POLYGON_OFFSET_FILL)?
        DirectXDepthBias(state.offset,currentDepthBits()==16):0));
    rs(D3DRS_SLOPESCALEDEPTHBIAS,bits(enabled(GL_POLYGON_OFFSET_FILL)?state.offsetFactor:0));
    const bool fixedLighting=!surface&&enabled(GL_LIGHTING);
    rs(D3DRS_LIGHTING,fixedLighting);
    if(fixedLighting) {
        rs(D3DRS_NORMALIZENORMALS,enabled(GL_NORMALIZE));
        rs(D3DRS_COLORVERTEX,TRUE);rs(D3DRS_DIFFUSEMATERIALSOURCE,D3DMCS_COLOR1);
        rs(D3DRS_AMBIENTMATERIALSOURCE,D3DMCS_COLOR1);
        rs(D3DRS_AMBIENT,color(state.ambient[0],state.ambient[1],state.ambient[2]));
        D3DMATERIAL9 material{};material.Diffuse={1,1,1,1};material.Ambient={1,1,1,1};device->SetMaterial(&material);
        D3DLIGHT9 light{};light.Type=D3DLIGHT_DIRECTIONAL;
        light.Direction={-state.lightPosition[0],-state.lightPosition[1],-state.lightPosition[2]};
        light.Diffuse={state.lightDiffuse[0],state.lightDiffuse[1],state.lightDiffuse[2],1};
        device->SetLight(0,&light);device->LightEnable(0,enabled(GL_LIGHT0));
    }
    const bool fixedFog=!surface&&enabled(GL_FOG);
    rs(D3DRS_FOGENABLE,fixedFog);
    if(fixedFog) {
        rs(D3DRS_FOGTABLEMODE,D3DFOG_NONE);
        rs(D3DRS_FOGVERTEXMODE,state.fogMode==GL_LINEAR?D3DFOG_LINEAR:state.fogMode==GL_EXP2?D3DFOG_EXP2:D3DFOG_EXP);
        const float immersion=underwaterFrame.enabled&&!environmentCaptureActive?underwaterFrame.immersion:0.0f;
        const float start=state.fogStart+(std::min(state.fogStart,5.0f)-state.fogStart)*immersion;
        const float end=state.fogEnd+(std::min(state.fogEnd,90.0f)-state.fogEnd)*immersion;
        std::array<float,3> fog{};
        for(unsigned axis=0;axis<3;++axis)fog[axis]=state.fog[axis]+(underwaterFrame.fogColor[axis]-state.fog[axis])*immersion;
        rs(D3DRS_RANGEFOGENABLE,TRUE);rs(D3DRS_FOGSTART,bits(start));rs(D3DRS_FOGEND,bits(end));
        rs(D3DRS_FOGCOLOR,color(fog[0],fog[1],fog[2]));
    }
    Matrix p=projection(),mv=matrices[0].back();
    if(!surface) {
        const Matrix unit=identity();
        device->SetTransform(D3DTS_WORLD,reinterpret_cast<const D3DMATRIX*>(mv.data()));
        device->SetTransform(D3DTS_VIEW,reinterpret_cast<const D3DMATRIX*>(unit.data()));
        device->SetTransform(D3DTS_PROJECTION,reinterpret_cast<const D3DMATRIX*>(p.data()));
    }
    auto it=textures.find(state.texture);
    const bool textured=enabled(GL_TEXTURE_2D)&&it!=textures.end()&&it->second.object;
    device->SetTexture(0,textured?it->second.object:nullptr);
    if(textured) {
        auto& t=it->second;
        const bool qualityWorld=graphicsQualityTarget&&surface&&!surface->psp&&
            surface!=aeroWaterShader&&surface!=&ps2CloudShader;
        const DWORD anisotropy=qualityWorld?DWORD(RequestedAnisotropy(graphicsQuality,true,maximumAnisotropy())):1;
        device->SetSamplerState(0,D3DSAMP_MINFILTER,qualityWorld?(anisotropy>1?D3DTEXF_ANISOTROPIC:D3DTEXF_LINEAR):textureMinificationFilter(t));
        device->SetSamplerState(0,D3DSAMP_MAGFILTER,qualityWorld?D3DTEXF_LINEAR:(t.magFilter==GL_NEAREST?D3DTEXF_POINT:D3DTEXF_LINEAR));
        device->SetSamplerState(0,D3DSAMP_MIPFILTER,qualityWorld?(t.object->GetLevelCount()>1?D3DTEXF_LINEAR:D3DTEXF_NONE):textureMipFilter(t));
        device->SetSamplerState(0,D3DSAMP_MAXANISOTROPY,anisotropy);
        device->SetSamplerState(0,D3DSAMP_ADDRESSU,t.wrapS==GL_REPEAT?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP);
        device->SetSamplerState(0,D3DSAMP_ADDRESSV,t.wrapT==GL_REPEAT?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP);
    }
    if(!surface) {
        device->SetTextureStageState(0,D3DTSS_COLOROP,textured?(state.texEnv==GL_REPLACE?D3DTOP_SELECTARG1:D3DTOP_MODULATE):D3DTOP_SELECTARG2);
        device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);device->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
        device->SetTextureStageState(0,D3DTSS_ALPHAOP,textured?(state.texEnv==GL_REPLACE?D3DTOP_SELECTARG1:D3DTOP_MODULATE):D3DTOP_SELECTARG2);
        device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);device->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
        device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    }
    device->SetFVF(vertexFormat);
    const auto secondary=textures.find(surfaceDualTexture);
    IDirect3DTexture9* second=surface&&surface!=&ps2CloudShader&&secondary!=textures.end()?
        secondary->second.object:nullptr;
    if(surface==aeroWaterShader)second=waterReactionTexture;
    device->SetTexture(1,second);
    if(second) {
        const bool pspSecondary=surface&&surface->psp&&secondary!=textures.end();
        const bool qualitySecondary=graphicsQualityTarget&&surface&&!surface->psp&&
            surface!=aeroWaterShader&&surface!=&ps2CloudShader&&
            secondary!=textures.end()&&surfaceDualTexture!=environmentTexture;
        const DWORD anisotropy=qualitySecondary?DWORD(RequestedAnisotropy(
            graphicsQuality,true,maximumAnisotropy())):1;
        device->SetSamplerState(1,D3DSAMP_MINFILTER,qualitySecondary?
            (anisotropy>1?D3DTEXF_ANISOTROPIC:D3DTEXF_LINEAR):
            pspSecondary?textureMinificationFilter(secondary->second):D3DTEXF_LINEAR);
        device->SetSamplerState(1,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
        device->SetSamplerState(1,D3DSAMP_MIPFILTER,qualitySecondary?
            (second->GetLevelCount()>1?D3DTEXF_LINEAR:D3DTEXF_NONE):
            pspSecondary?textureMipFilter(secondary->second):D3DTEXF_NONE);
        device->SetSamplerState(1,D3DSAMP_MAXANISOTROPY,anisotropy);
        const bool clampSecondary=surface==aeroWaterShader||
            (constants[56]==2.0f&&(!surface||!surface->ps2))||constants[56]==4.0f;
        const bool repeatU=!clampSecondary&&secondary!=textures.end()&&secondary->second.wrapS==GL_REPEAT;
        const bool repeatV=!clampSecondary&&secondary!=textures.end()&&secondary->second.wrapT==GL_REPEAT;
        device->SetSamplerState(1,D3DSAMP_ADDRESSU,repeatU?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP);
        device->SetSamplerState(1,D3DSAMP_ADDRESSV,repeatV?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP);
    }
    const auto spectrum=textures.find(waterSpectrumTexture);
    device->SetTexture(2,surface==aeroWaterShader&&spectrum!=textures.end()?spectrum->second.object:nullptr);
    const auto planar=textures.find(waterPlanarTexture);
    device->SetTexture(3,surface==aeroWaterShader&&planar!=textures.end()?planar->second.object:nullptr);
    if(surface==aeroWaterShader) {
        device->SetSamplerState(3,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
        device->SetSamplerState(3,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
        device->SetSamplerState(3,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        device->SetSamplerState(3,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
        device->SetSamplerState(3,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
        device->SetSamplerState(2,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
        device->SetSamplerState(2,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
        device->SetSamplerState(2,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        device->SetSamplerState(2,D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);
        device->SetSamplerState(2,D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP);
    }
    device->SetVertexShader(surface?surface->vertex:nullptr);device->SetPixelShader(surface?surface->pixel:nullptr);
    if(surface) {
        Matrix mvp=multiply(p,mv);
        std::copy(mv.begin(),mv.end(),constants.begin());std::copy(mvp.begin(),mvp.end(),constants.begin()+16);
        constants[46]=textured&&surfaceUsesTexture?1.f:0.f;constants[50]=state.alphaRef;constants[51]=enabled(GL_ALPHA_TEST)?1.f:0.f;
        if(surface->psp) {
            const auto rasterScale=PspTextureRasterScale(int(viewport.Width),int(viewport.Height));
            constants[62]=rasterScale[0];
            constants[63]=rasterScale[1];
            D3DSURFACE_DESC description{};
            constants[76]=constants[77]=constants[78]=0.0f;
            if(textured&&surfaceUsesTexture&&SUCCEEDED(it->second.object->GetLevelDesc(0,&description))) {
                constants[76]=float(description.Width);
                constants[77]=float(description.Height);
                constants[78]=float(it->second.object->GetLevelCount()-1);
            }
            constants[116]=constants[117]=0.0f;
            if(second&&SUCCEEDED(second->GetLevelDesc(0,&description))) {
                constants[116]=float(description.Width);
                constants[117]=float(description.Height);
            }
        }
        const UINT constantCount=(surface->ps2||surface==&aeroUltraHighShader)?35:surface->psp?30:surface->neo?21:19;
        device->SetVertexShaderConstantF(0,constants.data(),constantCount);
        device->SetPixelShaderConstantF(0,constants.data(),constantCount);
        if(surface==&aeroUltraHighShader)bindAeroShadows9();
        if(surface==aeroWaterShader) {
            device->SetVertexShaderConstantF(14,aeroWaterConstants.data(),12);
            device->SetPixelShaderConstantF(14,aeroWaterConstants.data(),12);
            device->SetPixelShaderConstantF(26,waterPlanarConstants.data(),5);
        }
    }
}
bool drawVertices9(D3DPRIMITIVETYPE type,UINT primitives,const std::vector<Vertex>& input) {
    if(input.size()>vertexCapacity9) return false;
    if(!triedVertexBuffer9) {
        triedVertexBuffer9=true;
        if(FAILED(device->CreateVertexBuffer(vertexCapacity9*sizeof(Vertex),D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,
            vertexFormat,D3DPOOL_DEFAULT,&vertices9,nullptr))) return false;
    }
    if(!vertices9) return false;

    // # Leave the last draw alone until the buffer fills up.
    const UINT count=UINT(input.size());
    if(firstVertex9+count>vertexCapacity9) firstVertex9=0;
    const DWORD flags=firstVertex9?D3DLOCK_NOOVERWRITE:D3DLOCK_DISCARD;
    const UINT bytes=count*sizeof(Vertex);
    void* destination=nullptr;
    if(FAILED(vertices9->Lock(firstVertex9*sizeof(Vertex),bytes,&destination,flags))) return false;
    std::memcpy(destination,input.data(),bytes);
    check(vertices9->Unlock(),"Unlock vertices");
    if(FAILED(device->SetStreamSource(0,vertices9,0,sizeof(Vertex)))) return false;
    check(device->DrawPrimitive(type,firstVertex9,primitives),"DirectX 9 draw");
    firstVertex9+=count;
    return true;
}

void submit(GLenum mode,const std::vector<Vertex>& input) {
    // Clear or the first draw opens the scene; present closes it for the next frame's device check.
    if(input.empty()||(!inScene&&!ready()))return;
    const std::vector<Vertex>* data=&input;expanded.clear();
    D3DPRIMITIVETYPE topology=D3DPT_TRIANGLELIST;UINT count=0;
    if(mode==GL_QUADS) {
        for(size_t i=0;i+3<input.size();i+=4) for(int k:{0,1,2,0,2,3}) expanded.push_back(input[i+k]);
        data=&expanded;count=UINT(expanded.size()/3);
    } else if(mode==GL_QUAD_STRIP) {
        for(size_t i=0;i+3<input.size();i+=2) for(int k:{0,1,3,0,3,2}) expanded.push_back(input[i+k]);
        data=&expanded;count=UINT(expanded.size()/3);
    } else if(mode==GL_LINE_LOOP) {
        expanded=input;expanded.push_back(input.front());data=&expanded;topology=D3DPT_LINESTRIP;count=UINT(input.size());
    } else if(mode==GL_TRIANGLES||(dx11.device&&mode==0x000E))count=UINT(input.size()/3);
    else if(mode==GL_TRIANGLE_STRIP){topology=D3DPT_TRIANGLESTRIP;count=input.size()>2?UINT(input.size()-2):0;}
    else if(mode==GL_TRIANGLE_FAN||mode==GL_POLYGON){
        count=input.size()>2?UINT(input.size()-2):0;
        if(dx11.device) {
            for(size_t i=2;i<input.size();++i) {
                expanded.push_back(input[0]);expanded.push_back(input[i-1]);expanded.push_back(input[i]);
            }
            data=&expanded;
        } else topology=D3DPT_TRIANGLEFAN;
    }
    else if(mode==GL_LINES){topology=D3DPT_LINELIST;count=UINT(input.size()/2);}
    else if(mode==GL_LINE_STRIP){topology=D3DPT_LINESTRIP;count=input.size()>1?UINT(input.size()-1):0;}
    else if(mode==GL_POINTS){topology=D3DPT_POINTLIST;count=UINT(input.size());}
    else {lastError=GL_INVALID_ENUM;return;}
    if(!count)return;
    if(dx11.device){submit11(topology,*data);return;}
    applyState();
    if(!drawVertices9(topology,count,*data))
        check(device->DrawPrimitiveUP(topology,count,data->data(),sizeof(Vertex)),"DirectX 9 draw");
}
void shutdown() {
    recordingTessellation11=nullptr;lastTessellation11.clear();
    resetUltraFrame();
    resetDirectSceneProbe();
    releaseVehicleEnvironmentCapture();
    releaseAuxiliaryEnvironmentTargets();
    setAeroUltraDiffuseVolume(nullptr);
    setAeroUltraCloudShadow(nullptr);
    setAeroRayShadowScene(nullptr);
    actorRayShadow11={};
    if(dx11.context)dx11.context->ClearState();
    volume11.reset();clusterLights11.reset();drawingMoon11=false;beforeMoonSurface11=nullptr;
    shadowDrawDepth11=nullptr;surfaceTessellationRequested11=false;preparedWorldGeometry11=false;
    particleFlow11={};softParticleFrame11=softParticleMaterial11=false;
    releaseAeroShadows9();
    release(shadowCaster9.vertex);release(shadowCaster9.pixel);shadowCaster9={};
    shadowData11={};shadowFrames={};aeroShadowDrawing=false;aeroShadowSize=0;
    for(auto& sampler:samplers11)sampler.Reset();
    raster11.Reset();testing11.Reset();blending11.Reset();
    waterDepthView11.Reset();waterDepthTexture11.Reset();
    dx11={};
    if(device) {endScene();device->SetTexture(0,nullptr);device->SetVertexShader(nullptr);device->SetPixelShader(nullptr);}
    release(blurHistory);blurHistoryReady=false;
    release(screenDropletCapture);release(screenDropletMask);release(screenDropletGlow);release(screenDropletUltraShader);
    screenDropletUltraAttempted=false;screenDropletPlayback.reset();
    releaseRefraction9();
    releasePs2PostEffects();
    releaseFxaa();
    for(auto& t:textures) release(t.second.object);
    textures.clear();glyphs.clear();
    for(auto& s:aeroMaterials){release(s.vertex);release(s.pixel);s={};}
    for(auto& s:pspShaders){release(s.vertex);release(s.pixel);s={};}
    for(auto& s:ps2Shaders){release(s.vertex);release(s.pixel);s={};}
    release(neoShader.vertex);release(neoShader.pixel);neoShader={};
    release(weaponFinishShader.vertex);release(weaponFinishShader.pixel);weaponFinishShader={};
    for(auto& shader:waterShaders){release(shader.vertex);release(shader.pixel);shader={};}
    aeroWaterShader=&waterShaders.front();
    waterScene11=false;
    release(aeroUltraHighShader.vertex);release(aeroUltraHighShader.pixel);aeroUltraHighShader={};
    for(auto*& shader:ultraLowParticleShaders)release(shader);
    ultraLowParticleAttempted.fill(false);
    release(ps2CloudShader.vertex);release(ps2CloudShader.pixel);ps2CloudShader={};
    ps2CloudPreviousSurface=nullptr;ps2CloudPreviousUsesTexture=false;
    ps2CloudPreviousDualTexture=0;ps2CloudActive=false;
    release(waterReactionTexture);surface=nullptr;
    releaseVertices9();
    release(device);release(api);window=nullptr;current=false;currentDeviceContext=nullptr;
    presentationIntervalChanged=false;
    vertices.clear();expanded.clear();attributes.clear();clients.clear();inScene=false;
}
Shader& surfaceShader(eShaderKind kind,int consoleProfile) {
    // # The map and trees use the same lighting.
    const bool prelit=kind==eShaderKind::World||kind==eShaderKind::Vegetation;
    const bool reflection=kind==eShaderKind::Vehicle||kind==eShaderKind::Generic;
    return consoleProfile==NeoShaderProfile?neoShader:
        consoleProfile==PspShaderProfile?pspShaders[prelit?0:1]:
        consoleProfile==Ps2ShaderProfile?ps2Shaders[prelit?0:reflection?1:2]:aeroMaterials[size_t(kind)];
}
bool compileSurface(Shader& shader,bool vcs,eShaderKind kind,int consoleProfile=-1) {
    if(shader.attempted)return shader.vertex&&shader.pixel;
    shader.attempted=true;
    shader.neo=consoleProfile==4;
    shader.psp=consoleProfile==3;
    shader.ps2=consoleProfile==2;
    std::string source;
    const D3D_SHADER_MACRO neoDefines[]={{"VCS_DX9","1"},{nullptr,nullptr}};
    const D3D_SHADER_MACRO* defines=shader.neo ? neoDefines : nullptr;
    if(shader.neo) source=VcsNeoShader;
    else if(!DirectX9ShaderSource(vcs,kind,consoleProfile,source)) {
        diagnostic="Could not prepare the DirectX 9 shader source.";
        return false;
    }
    ID3DBlob *vs=nullptr,*ps=nullptr,*errors=nullptr;
    HRESULT hr=VcsD3DCompile(source.data(),source.size(),"VCS surface",defines,nullptr,
        shader.neo?"VSVcsNeo":"VSMain","vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vs,&errors);
    if(FAILED(hr)){diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):"DirectX vertex shader compilation failed";release(errors);return false;}release(errors);
    hr=VcsD3DCompile(source.data(),source.size(),"VCS surface",defines,nullptr,
        shader.neo?"PSVcsNeo":"PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&ps,&errors);
    if(FAILED(hr)){diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):"DirectX pixel shader compilation failed";release(errors);release(vs);return false;}release(errors);
    hr=device->CreateVertexShader(static_cast<const DWORD*>(vs->GetBufferPointer()),&shader.vertex);
    if(SUCCEEDED(hr))hr=device->CreatePixelShader(static_cast<const DWORD*>(ps->GetBufferPointer()),&shader.pixel);
    release(vs);release(ps);
    if(FAILED(hr)){release(shader.vertex);release(shader.pixel);diagnostic="DirectX shader creation failed";return false;}
    return true;
}
bool compileAeroUltraHigh() {
    if(aeroUltraHighShader.attempted)return aeroUltraHighShader.vertex&&aeroUltraHighShader.pixel;
    aeroUltraHighShader.attempted=true;
    ID3DBlob *vertex=nullptr,*pixel=nullptr,*errors=nullptr;
    const size_t sourceSize=std::strlen(AeroUltraHighHlsl);
    const D3D_SHADER_MACRO defines[]={{"REVCS_ULTRA_COMPACT","1"},{nullptr,nullptr}};
    HRESULT hr=VcsD3DCompile(AeroUltraHighHlsl,sourceSize,"Aero",defines,nullptr,
        "VSMain","vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vertex,&errors);
    release(errors);
    if(SUCCEEDED(hr)) {
        hr=VcsD3DCompile(AeroUltraHighHlsl,sourceSize,"Aero",defines,nullptr,
            "PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&pixel,&errors);
        release(errors);
    }
    if(SUCCEEDED(hr))hr=device->CreateVertexShader(static_cast<const DWORD*>(vertex->GetBufferPointer()),&aeroUltraHighShader.vertex);
    if(SUCCEEDED(hr))hr=device->CreatePixelShader(static_cast<const DWORD*>(pixel->GetBufferPointer()),&aeroUltraHighShader.pixel);
    release(vertex);release(pixel);
    if(FAILED(hr)) {
        release(aeroUltraHighShader.vertex);release(aeroUltraHighShader.pixel);
        return false;
    }
    return true;
}
bool compileUltraDroplet() {
    if(screenDropletUltraAttempted)return screenDropletUltraShader!=nullptr;
    screenDropletUltraAttempted=true;
    if(!device)return false;
    ID3DBlob *code=nullptr,*errors=nullptr;
    const size_t length=std::strlen(UltraDropletHlsl);
    HRESULT hr=VcsD3DCompile(UltraDropletHlsl,length,"Ultra water droplets",
        nullptr,nullptr,"PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    release(errors);
    if(SUCCEEDED(hr)&&code)
        hr=device->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()),
            &screenDropletUltraShader);
    release(code);
    if(FAILED(hr))release(screenDropletUltraShader);
    return screenDropletUltraShader!=nullptr;
}
}
bool direct3D11(){return dx11.device.Get()!=nullptr;}
const std::string& adapterDescription(){return dx11.adapter;}
bool active(){return device!=nullptr||direct3D11();}
bool prepareShaderProfile(int profile) {
    if(!device||direct3D11())return true;
    const int consoleProfile=profile==AeroShaderProfile?-1:profile;
    // # Check every material before leaving the current shader.
    for(auto kind:{eShaderKind::World,eShaderKind::Vehicle,eShaderKind::Pedestrian,
                   eShaderKind::Vegetation,eShaderKind::Generic}) {
        auto& shader=surfaceShader(kind,consoleProfile);
        if(!compileSurface(shader,true,kind,consoleProfile)) {
            shader.attempted=false;
            return false;
        }
    }
    return true;
}
void setInspectionRendering(bool enabled){inspectionRendering11=enabled;}
void setDirectGameplayRendering(bool enabled){directGameplayRendering11=enabled;}
bool directGameplayRendering(){return dx11.device&&directGameplayRendering11;}

void aeroSurface11(bool enabled,eShaderKind kind,bool world,float wet,const float* view,
    bool tessellate,int quality) {
    const float profile=Dx11AeroSurfaceProfile(enabled,quality);
    surfaceTessellationRequested11=profile>4.5f&&tessellate;
    preparedWorldGeometry11=false;
    surfaceSettings11={profile,float(static_cast<int>(kind)),0,std::clamp(wet,0.f,1.f)};
    worldPerEye11=view?1.f/std::max(.000001f,std::hypot(view[0],view[1],view[2])):1.f;
    if(view)upEye11={view[8],view[9],view[10],world?1.f:0.f};
    else upEye11={0,0,1,world?1.f:0.f};
}
void traceTessellation11(bool enabled) {
    traceEnabled11=enabled;
    if(!enabled)lastTessellation11.clear();
}
std::string tessellationTimings11() {
    return lastTessellation11.empty()?"\nTessellation draw timings pending":lastTessellation11;
}
void aeroGround11(bool ground,bool preparedGeometry,bool preparedGrass) {
    preparedGrass11=preparedGrass;
    surfaceSettings11[2]=ground?1.f:0.f;
    // Consecutive world materials can share a surface. Only skip patches for the prebuilt mesh.
    preparedWorldGeometry11=preparedGeometry;
}
void aeroDetail11(GLuint detailTexture,float pomDepth) {
    pomDepth11=std::clamp(pomDepth,0.f,.03f);
    detailTexture11=detailTexture;
    palmDetailLight11={};
}
void worldCutout11(bool enabled) {
    state.worldCutout=enabled;
}
void aeroPalmDetail11(GLuint detailTexture,float sunEyeX,float sunEyeY,float sunEyeZ,float strength,float pomDepth) {
    pomDepth11=std::clamp(pomDepth,0.f,.03f);
    detailTexture11=detailTexture;
    palmDetailLight11={sunEyeX,sunEyeY,sunEyeZ,std::clamp(strength,0.f,1.f)};
}
struct IndexedTextureMesh {
    ComPtr<ID3D11Buffer> vertices11,indices11;
    IDirect3DVertexBuffer9* vertices = nullptr;
    IDirect3DIndexBuffer9* indices = nullptr;
    UINT vertexCount = 0, indexCount = 0;
};
static constexpr DWORD indexedTextureFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

template<class Mesh>
void releaseIndexedMesh(Mesh*& mesh) {
    if(!mesh)return;
    release(mesh->vertices);
    release(mesh->indices);
    delete mesh;
    mesh=nullptr;
}

template<class Mesh, class Input>
Mesh* createIndexedMesh(const std::vector<Input>& vertices, const std::vector<uint32_t>& indices,
        DWORD format) {
    if(!device || vertices.empty() || indices.empty() ||
        vertices.size()>UINT_MAX/sizeof(Input) || indices.size()>UINT_MAX/sizeof(uint32_t))return nullptr;
    auto* mesh=new Mesh;
    mesh->vertexCount=UINT(vertices.size());mesh->indexCount=UINT(indices.size());
    const UINT vertexBytes=mesh->vertexCount*sizeof(Input), indexBytes=mesh->indexCount*sizeof(uint32_t);
    HRESULT result=device->CreateVertexBuffer(vertexBytes,D3DUSAGE_WRITEONLY,format,
        D3DPOOL_MANAGED,&mesh->vertices,nullptr);
    if(SUCCEEDED(result)) result=device->CreateIndexBuffer(indexBytes,D3DUSAGE_WRITEONLY,D3DFMT_INDEX32,
        D3DPOOL_MANAGED,&mesh->indices,nullptr);
    void* dest=nullptr;
    if(SUCCEEDED(result))result=mesh->vertices->Lock(0,0,&dest,0);
    if(SUCCEEDED(result)) {
        std::memcpy(dest,vertices.data(),vertexBytes);
        result=mesh->vertices->Unlock();
    }
    if(SUCCEEDED(result))result=mesh->indices->Lock(0,0,&dest,0);
    if(SUCCEEDED(result)) {
        std::memcpy(dest,indices.data(),indexBytes);
        result=mesh->indices->Unlock();
    }
    if(FAILED(result))releaseIndexedMesh(mesh);
    return mesh;
}

template<class Mesh,class Input>
Mesh* createIndexedMesh11(const std::vector<Input>& input,const std::vector<uint32_t>& indices){
    if(input.empty()||indices.empty()||input.size()>UINT_MAX/sizeof(Input)||indices.size()>UINT_MAX/sizeof(uint32_t)||
            std::any_of(indices.begin(),indices.end(),[&](uint32_t index){return index>=input.size();}))return nullptr;
    auto mesh=std::make_unique<Mesh>();
    mesh->vertexCount=UINT(input.size());mesh->indexCount=UINT(indices.size());
    D3D11_BUFFER_DESC desc{};
    desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    desc.ByteWidth=UINT(input.size()*sizeof(Input));
    D3D11_SUBRESOURCE_DATA data{input.data(),0,0};
    HRESULT hr=dx11.device->CreateBuffer(&desc,&data,mesh->vertices11.GetAddressOf());
    if(FAILED(hr))return nullptr;
    desc.ByteWidth=UINT(indices.size()*sizeof(uint32_t));desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
    data.pSysMem=indices.data();
    hr=dx11.device->CreateBuffer(&desc,&data,mesh->indices11.GetAddressOf());
    return SUCCEEDED(hr)?mesh.release():nullptr;
}

void drawIndexRange11(const IndexedTextureMesh& mesh,UINT stride,UINT first,UINT count,bool tessellate=false) {
    const UINT offset=0;
    dx11.context->IASetVertexBuffers(0,1,mesh.vertices11.GetAddressOf(),&stride,&offset);
    dx11.context->IASetIndexBuffer(mesh.indices11.Get(),DXGI_FORMAT_R32_UINT,0);
    const auto primitive=tessellationTopology11(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,tessellate);
    dx11.context->IASetPrimitiveTopology(primitive);
    timedGeometry11(primitive,count,[&]{dx11.context->DrawIndexed(count,first,0);});
    if(!drawingMoon11&&!environmentCaptureActive&&enabled(GL_DEPTH_TEST)) {
        ++dx11.frameSceneDraws;dx11.frameSceneTriangles+=count/3;
    }
}

IndexedTextureMesh* createIndexedTextureMesh(const std::vector<IndexedTextureVertex>& vertices,
        const std::vector<uint32_t>& indices) {
    if(dx11.device){
        std::vector<Vertex> converted;
        converted.reserve(vertices.size());
        for(const auto& v:vertices){
            Vertex native{};native.x=v.x;native.y=v.y;native.z=v.z;native.u=v.u;native.v=v.v;native.color=v.color;
            converted.push_back(native);
        }
        return createIndexedMesh11<IndexedTextureMesh>(converted,indices);
    }
    return createIndexedMesh<IndexedTextureMesh>(vertices, indices, indexedTextureFormat);
}
void releaseIndexedTextureMesh(IndexedTextureMesh*& mesh) { releaseIndexedMesh(mesh); }

struct WeaponFinishMesh : IndexedTextureMesh {};
constexpr DWORD weaponFinishFormat = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE1(0);

WeaponFinishMesh* createWeaponFinishMesh(const std::vector<VcsWeaponFinishDraw::Vertex>& vertices,
        const std::vector<uint32_t>& indices) {
    if (indices.size()%3 || std::any_of(indices.begin(),indices.end(),
            [&](uint32_t i){return i>=vertices.size();})) return nullptr;
    if(dx11.device)return createIndexedMesh11<WeaponFinishMesh>(vertices,indices);
    return createIndexedMesh<WeaponFinishMesh>(vertices, indices, weaponFinishFormat);
}
void releaseWeaponFinishMesh(WeaponFinishMesh*& mesh) { releaseIndexedMesh(mesh); }

namespace {
constexpr char weaponFinishSource[] = R"HLSL(
row_major float4x4 modelView : register(c0);
row_major float4x4 modelViewProjection : register(c4);
float4 rightWorld : register(c8);
float4 upWorld : register(c9);
float4 backWorld : register(c10);
float4 horizon : register(c11);
float4 zenith : register(c12);
float4 groundColor : register(c13);
float4 sun : register(c14);
float4 lightDirection : register(c15);
float4 settings : register(c16);
sampler2D environment : register(s0);

struct FinishVaryings {
    float4 position : POSITION;
    float3 positionEye : TEXCOORD0;
    float3 normalEye : TEXCOORD1;
    float mask : TEXCOORD2;
};
FinishVaryings VSMain(float3 position : POSITION, float3 normal : NORMAL, float mask : TEXCOORD0) {
    FinishVaryings result;
    result.position = mul(float4(position,1.0),modelViewProjection);
    result.positionEye = mul(float4(position,1.0),modelView).xyz;
    float3 x = modelView[0].xyz, y = modelView[1].xyz, z = modelView[2].xyz;
    float3 nx = cross(y,z), ny = cross(z,x), nz = cross(x,y);
    result.normalEye = (nx*normal.x + ny*normal.y + nz*normal.z) * sign(dot(x,nx));
    result.mask = mask;
    return result;
}
float2 atlasUv(float3 ray) {
    float3 a = abs(ray);
    float2 uv;
    float face;
    if (a.x >= a.y && a.x >= a.z) {
        face = ray.x >= 0.0 ? 0.0 : 1.0;
        uv = float2(ray.x >= 0.0 ? -ray.z : ray.z,-ray.y) / max(a.x,.00001);
    } else if (a.y >= a.z) {
        face = ray.y >= 0.0 ? 2.0 : 3.0;
        uv = float2(ray.x,ray.y >= 0.0 ? ray.z : -ray.z) / max(a.y,.00001);
    } else {
        face = ray.z >= 0.0 ? 4.0 : 5.0;
        uv = float2(ray.z >= 0.0 ? ray.x : -ray.x,-ray.y) / max(a.z,.00001);
    }
    float inset = .5/max(settings.z,1.0);
    uv = clamp(uv*.5+.5,inset,1.0-inset);
    uv = (float2(fmod(face,3.0),floor(face/3.0))+uv)/float2(3.0,2.0);
    // The captured Direct3D render target has its origin at the upper left.
    return float2(uv.x,1.0-uv.y);
}
float4 PSMain(FinishVaryings input) : COLOR0 {
    if (input.mask <= .001) discard;
    float3 n = normalize(input.normalEye), v = normalize(-input.positionEye);
    float3 eyeRay = reflect(-v,n);
    float3 ray = normalize(rightWorld.xyz*eyeRay.x + upWorld.xyz*eyeRay.y + backWorld.xyz*eyeRay.z);
    float3 sky = lerp(groundColor.rgb,horizon.rgb,smoothstep(-.45,.08,ray.z));
    sky = lerp(sky,zenith.rgb,smoothstep(.08,.88,ray.z));
    float3 radiance = sky;
    if (settings.y > 1.5) {
        radiance = lerp(sky,tex2D(environment,atlasUv(ray)).rgb,.78);
    } else if (settings.y > .5) {
        float3 sampleColor = tex2D(environment,saturate(eyeRay.xy*.5+.5)).rgb;
        radiance = sky*.65+sampleColor*(.13+.52*sky);
    }
    float fresnel = .22+.65*pow(1.0-saturate(abs(dot(n,v))),4.0);
    float specular = pow(max(dot(ray,normalize(lightDirection.xyz)),0.0),lerp(12.0,96.0,input.mask));
    return float4(radiance*fresnel+sun.rgb*specular*.9,saturate(input.mask*settings.x));
}
)HLSL";

bool prepareWeaponFinishShader() {
    if (weaponFinishShader.attempted) return weaponFinishShader.vertex && weaponFinishShader.pixel;
    weaponFinishShader.attempted = true;
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    for (bool vertex : {true,false}) {
        HRESULT hr = VcsD3DCompile(weaponFinishSource,sizeof(weaponFinishSource)-1,
            "Weapon finish",nullptr,nullptr,vertex ? "VSMain" : "PSMain",vertex ? "vs_3_0" : "ps_3_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
        if (SUCCEEDED(hr)) {
            const auto* words = static_cast<const DWORD*>(code->GetBufferPointer());
            hr = vertex ? device->CreateVertexShader(words,&weaponFinishShader.vertex) :
                device->CreatePixelShader(words,&weaponFinishShader.pixel);
        }
        if (FAILED(hr)) {
            diagnostic = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()),
                errors->GetBufferSize()) : "Could not prepare the Direct3D weapon finish shader.";
            release(errors); release(code);
            release(weaponFinishShader.vertex); release(weaponFinishShader.pixel);
            return false;
        }
        release(errors); release(code);
    }
    return true;
}
}

void drawWeaponFinishMesh(const WeaponFinishMesh& mesh, const VcsWeaponFinishDraw::Light& light) {
    if(dx11.device){
        if(!mesh.indexCount||light.alpha<=0||!ready11())return;
        applyState11();
        std::array<float,68> params{};
        const auto& mv=matrices[0].back();
        const auto mvp=multiply(matrices[1].back(),mv);
        std::copy(mv.begin(),mv.end(),params.begin());
        std::copy(mvp.begin(),mvp.end(),params.begin()+16);
        const std::array<std::array<float,3>,8> colors={light.eyeToWorld[0],light.eyeToWorld[1],light.eyeToWorld[2],
            light.horizon,light.zenith,light.ground,light.sun,light.lightDirection};
        for(size_t i=0;i<colors.size();++i)std::copy_n(colors[i].begin(),3,&params[32+i*4]);
        const auto it=textures.find(light.environment);
        ID3D11ShaderResourceView* view=it!=textures.end()?it->second.native11.view.Get():nullptr;
        params[64]=light.alpha;params[65]=view?float(light.mapMode):0.f;params[66]=float(light.faceSize);
        dx11.finish.bind(dx11.context.Get(),params.data());
        dx11.context->PSSetShaderResources(0,1,&view);
        drawIndexRange11(mesh,sizeof(VcsWeaponFinishDraw::Vertex),0,mesh.indexCount);
        return;
    }
    if (!device || !mesh.indexCount || light.alpha <= 0 || (!inScene && !ready()) ||
            !prepareWeaponFinishShader()) return;
    IDirect3DStateBlock9* previous = nullptr;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL,&previous))) return;
    if (FAILED(previous->Capture())) {
        release(previous);
        return;
    }
    applyState();
    const Matrix& mv = matrices[0].back();
    const Matrix mvp = multiply(projection(),mv);
    const auto texture = textures.find(light.environment);
    auto* environment = texture != textures.end() ? texture->second.object : nullptr;
    const float params[4] = {light.alpha,environment ? float(light.mapMode) : 0.0f,float(light.faceSize),0};
    float colors[8][4]{};
    const std::array<std::array<float,3>,8> lighting = {light.eyeToWorld[0],light.eyeToWorld[1],
        light.eyeToWorld[2],light.horizon,light.zenith,light.ground,light.sun,light.lightDirection};
    for (size_t i=0;i<lighting.size();++i) std::copy(lighting[i].begin(),lighting[i].end(),colors[i]);
    device->SetFVF(weaponFinishFormat);
    device->SetVertexShader(weaponFinishShader.vertex);
    device->SetPixelShader(weaponFinishShader.pixel);
    device->SetVertexShaderConstantF(0,mv.data(),4);
    device->SetVertexShaderConstantF(4,mvp.data(),4);
    device->SetPixelShaderConstantF(8,colors[0],8);
    device->SetPixelShaderConstantF(16,params,1);
    device->SetTexture(0,environment);
    device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
    device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
    device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
    device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
    device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    device->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
    device->SetRenderState(D3DRS_FOGENABLE,FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED |
        D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
    device->SetStreamSource(0,mesh.vertices,0,sizeof(VcsWeaponFinishDraw::Vertex));
    device->SetIndices(mesh.indices);
    const auto result = device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,mesh.vertexCount,0,mesh.indexCount/3);
    const auto restored = previous->Apply();
    release(previous);
    check(restored,"Direct3D weapon finish state restore");
    check(result,"Direct3D weapon finish draw");
}

void drawIndexedTextureMesh(const IndexedTextureMesh& mesh, unsigned firstIndex, unsigned count, bool vertexColor) {
    if(count<3 || firstIndex>mesh.indexCount || count>mesh.indexCount-firstIndex || (!inScene&&!ready()))return;
    if(dx11.device){
        const DWORD c=state.vertex.color;
        const Float4 tint{float((c>>16)&255)/255.f,float((c>>8)&255)/255.f,float(c&255)/255.f,float(c>>24)/255.f};
        applyState11(vertexColor?Float4{0,0,0,-1}:tint);
        drawIndexRange11(mesh,sizeof(Vertex),firstIndex,count,true);return;
    }
    applyState();
    device->SetFVF(indexedTextureFormat);
    if(!vertexColor) {
        device->SetRenderState(D3DRS_TEXTUREFACTOR,state.vertex.color);
        device->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_TFACTOR);
    }
    device->SetStreamSource(0,mesh.vertices,0,sizeof(IndexedTextureVertex));
    device->SetIndices(mesh.indices);
    const HRESULT result=device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,mesh.vertexCount,firstIndex,count/3);
    device->SetStreamSource(0,nullptr,0,0);
    device->SetIndices(nullptr);
    check(result,"Direct3D indexed mesh");
}

void setUnlimitedPresentation(bool enabled) {
    if(dx11.device){dx11.interval=enabled?0u:1u;return;}
    if(!device)return;
    const UINT interval=enabled?D3DPRESENT_INTERVAL_IMMEDIATE:D3DPRESENT_INTERVAL_ONE;
    if(presentParameters.PresentationInterval!=interval) {
        presentParameters.PresentationInterval=interval;
        presentationIntervalChanged=true;
    }
}
std::string geometryFrameStatus() {
    if(!dx11.device)return {};
    return std::to_string(dx11.lastSceneDraws)+" depth-tested scene draws, "+
        std::to_string(dx11.lastSceneTriangles)+" submitted triangles, "+
        std::to_string(dx11.lastUploadBytes/1024)+" KiB transient geometry; "+
        (inspectionRendering11?"Viewer":directGameplayRendering11?"Direct gameplay":"Advanced gameplay")+
        (geometryValidation11.empty()?std::string():". "+geometryValidation11);
}
bool requested(){return chosen;}
const std::string& error(){return diagnostic;}
const std::string& rendererStartupStatus(){return startupDiagnostic;}
bool tessellationAvailable11(){return dx11.tessellationAvailable();}
int savedRenderer() {
    DWORD renderer=0,size=sizeof(renderer);
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Reigns Studios\\reVCS",L"Renderer",
        RRF_RT_REG_DWORD,nullptr,&renderer,&size)==ERROR_SUCCESS&&(renderer==1||renderer==2)?int(renderer):2;
}
bool saveRenderer(int renderer) {
    if(renderer<1||renderer>2)return false;
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Reigns Studios\\reVCS",0,nullptr,0,
        KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    const DWORD value=DWORD(renderer);
    const bool saved=RegSetValueExW(key,L"Renderer",0,REG_DWORD,
        reinterpret_cast<const BYTE*>(&value),sizeof(value))==ERROR_SUCCESS;
    RegCloseKey(key);return saved;
}
void selectRenderer(int renderer) {
    chosen=renderer==1||renderer==2 ? renderer : savedRenderer();
    diagnostic.clear();
    startupDiagnostic.clear();
}
HGLRC wglCreateContext(HDC dc) {
    window=WindowFromDC(dc);
    if(chosen==2) {
        RECT rect{};
        GetClientRect(window,&rect);
        const HRESULT hr=dx11.create(window,UINT(std::max(1L,rect.right)),UINT(std::max(1L,rect.bottom)),
            sizeof(Dx11MaterialConstants));
        if(FAILED(hr)) {
            startupDiagnostic = dx11.startupFailure(hr) + ". Trying DirectX 9. ";
            OutputDebugStringA((startupDiagnostic+"\n").c_str());
            shutdown();
            chosen=1;
            return VcsDx::wglCreateContext(dc);
        }
        startupDiagnostic = "Direct3D 11 initialized on " + dx11.adapter +
            (dx11.featureLevel == D3D_FEATURE_LEVEL_11_1 ? " (feature level 11.1)" : " (feature level 11.0)");
        if (!dx11.optionalWarnings.empty()) startupDiagnostic += ". " + dx11.optionalWarnings;
        OutputDebugStringA((startupDiagnostic+"\n").c_str());
        for(auto& stack:matrices){stack.clear();stack.push_back(identity());}
        state={};client={};nextTexture=1;nextList=1;
#ifndef NDEBUG
        geometryValidation11=verifyGeometry11();
        startupDiagnostic+=". "+geometryValidation11;
        OutputDebugStringA((geometryValidation11+"\n").c_str());
#endif
        diagnostic.clear();return contextHandle();
    }
    if(!VcsFindD3DCompiler()) {
        diagnostic=startupDiagnostic+"DirectX 9 needs d3dcompiler_47.dll, d3dcompiler_46.dll or d3dcompiler_43.dll.";
        return nullptr;
    }
    api=Direct3DCreate9(D3D_SDK_VERSION);
    HRESULT hr=E_FAIL;
    if(api) {
        RECT r{};GetClientRect(window,&r);presentParameters={};
        presentParameters.Windowed=TRUE;presentParameters.SwapEffect=D3DSWAPEFFECT_DISCARD;
        presentParameters.hDeviceWindow=window;presentParameters.BackBufferFormat=D3DFMT_UNKNOWN;
        presentParameters.BackBufferWidth=UINT(std::max(1L,r.right));presentParameters.BackBufferHeight=UINT(std::max(1L,r.bottom));
        presentParameters.EnableAutoDepthStencil=TRUE;presentParameters.AutoDepthStencilFormat=D3DFMT_D24S8;
        presentParameters.PresentationInterval=D3DPRESENT_INTERVAL_ONE;
        D3DDISPLAYMODE displayMode{};
        const bool haveDisplayMode = SUCCEEDED(api->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &displayMode));
        for (auto samples : {D3DMULTISAMPLE_4_SAMPLES, D3DMULTISAMPLE_2_SAMPLES, D3DMULTISAMPLE_NONE}) {
            for (auto format : DirectXDepthFormats) {
                const D3DFORMAT depth=nativeDepthFormat(format);
                if (samples != D3DMULTISAMPLE_NONE) {
                    DWORD colorQuality = 0;
                    DWORD depthQuality = 0;
                    if (!haveDisplayMode ||
                        FAILED(api->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                            displayMode.Format, TRUE, samples, &colorQuality)) ||
                        FAILED(api->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                            depth, TRUE, samples, &depthQuality)) || !colorQuality || !depthQuality) continue;
                }
                presentParameters.AutoDepthStencilFormat = depth;
                presentParameters.MultiSampleType = samples;
                presentParameters.MultiSampleQuality = 0;
                hr = api->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                    D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &presentParameters, &device);
                if (FAILED(hr)) hr = api->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                    D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &presentParameters, &device);
                if (SUCCEEDED(hr)) break;
            }
            if (SUCCEEDED(hr)) break;
        }
    }
    if(SUCCEEDED(hr)) {
        D3DCAPS9 caps{};
        hr=device->GetDeviceCaps(&caps);
        if(SUCCEEDED(hr))deviceCapabilities=caps;
        if(SUCCEEDED(hr)&&(caps.VertexShaderVersion<D3DVS_VERSION(3,0)||caps.PixelShaderVersion<D3DPS_VERSION(3,0))) {
            diagnostic="Direct3D Shader Model 3 is unavailable.";hr=E_FAIL;
        }
    }
    if(FAILED(hr)) {
        shutdown();
        if(diagnostic.empty()) diagnostic="DirectX 9 could not start.";
        diagnostic=startupDiagnostic+diagnostic;
        return nullptr;
    }
    startupDiagnostic+="DirectX 9 initialized.";
    OutputDebugStringA((startupDiagnostic+"\n").c_str());
    for(auto& stack:matrices){stack.clear();stack.push_back(identity());}
    state={};client={};nextTexture=1;nextList=1;diagnostic.clear();
    return contextHandle();
}
BOOL wglDeleteContext(HGLRC){shutdown();return TRUE;}
BOOL wglMakeCurrent(HDC dc,HGLRC context){current=context!=nullptr;currentDeviceContext=current?dc:nullptr;return TRUE;}
HGLRC wglGetCurrentContext(){return current?contextHandle():nullptr;}
HDC wglGetCurrentDC(){return current?currentDeviceContext:nullptr;}
BOOL present(HDC) {
    if(dx11.device) {
        inScene=false;
        dx11.finishGeometryFrame();
        // The viewport scheduler already limits submissions. Avoid a second
        // refresh wait when the scene itself used the entire 60 Hz budget.
        using Clock=std::chrono::steady_clock;
        static thread_local Clock::time_point presented{};
        const auto elapsed=Clock::now()-presented;
        const bool late=dx11.lastSceneDraws>0&&presented!=Clock::time_point{}&&
            elapsed>=std::chrono::duration<double>(1.0/60.0)&&elapsed<std::chrono::milliseconds(250);
        HRESULT hr=dx11.chain->Present(late?0u:dx11.interval,0);
        presented=SUCCEEDED(hr)&&hr!=DXGI_STATUS_OCCLUDED?Clock::now():Clock::time_point{};
        if(hr==DXGI_STATUS_OCCLUDED)return TRUE;
        if(hr==DXGI_ERROR_DEVICE_REMOVED||hr==DXGI_ERROR_DEVICE_RESET) {
            diagnostic="Direct3D 11 device lost (HRESULT "+std::to_string(static_cast<unsigned long>(dx11.device->GetDeviceRemovedReason()))+").";
            return FALSE;
        }
        check(hr,"Direct3D 11 present");return TRUE;
    }
    endScene();HRESULT hr=device->Present(nullptr,nullptr,nullptr,nullptr);
    if(hr==D3DERR_DEVICELOST)return FALSE;
    check(hr,"Direct3D Present");return TRUE;
}
void drawSpeedTunnel(float strength) {
    if(!dx11.device||!(strength>.002f)||environmentCaptureActive||!ready11())return;
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    copyFrame11(dx11.sceneCopy);
    auto constants=filterConstants11(5);
    constants.texel[3]=std::min(1.f,strength);
    filterDraw11(constants,viewport11(),dx11.color.Get(),dx11.sceneCopy.view.Get(),nullptr);
}

void drawAeroContactAo(float strength,int directions) {
    if(!dx11.device||!dx11.depthView||environmentCaptureActive||drawingMoon11||inspectionRendering11||
        !(strength>0)||(directions!=4&&directions!=6)||!ready11())return;
    const auto& view=matrices[0].back();
    const auto& projection=matrices[1].back();
    const float scale=std::hypot(view[0],view[1],view[2]);
    if(!std::isfinite(scale)||scale<=.0001f||std::abs(projection[11])<.0001f)return;
    auto constants=filterConstants11(6);
    if(!UnderwaterInverseViewProjection(projection.data(),identity().data(),
        constants.waterInverseViewProjection))return;
    const auto viewport=viewport11();
    constants.parameters={strength,float(directions),2.5f*scale,.5f*viewport.Height*std::abs(projection[5])};
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    copyFrame11(dx11.sceneCopy);
    filterDraw11(constants,viewport,dx11.color.Get(),dx11.sceneCopy.view.Get(),dx11.depthView.Get());
}

void drawFrameBlur(unsigned opacity) {
    if(dx11.device){drawFrameBlur11(opacity);return;}
    if(!opacity||!ready()) {blurHistoryReady=false;return;}
    static std::array<int,4> previousViewport{};
    if(previousViewport!=state.viewport)blurHistoryReady=false;
    previousViewport=state.viewport;
    IDirect3DSurface9* source=nullptr;
    D3DSURFACE_DESC desc{};
    HRESULT result=device->GetRenderTarget(0,&source);
    if(SUCCEEDED(result))result=source->GetDesc(&desc);
    if(SUCCEEDED(result)&&!blurHistory)
        result=device->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,desc.Format,
            D3DPOOL_DEFAULT,&blurHistory,nullptr);
    if(SUCCEEDED(result)&&blurHistoryReady) {
        const State previous=state;
        state.enabled={GL_BLEND,GL_TEXTURE_2D};
        state.viewport={0,0,int(desc.Width),int(desc.Height)};
        state.polygon=GL_FILL;state.depthWrite=false;
        state.src=GL_SRC_ALPHA;state.dst=GL_ONE_MINUS_SRC_ALPHA;
        applyState();
        device->SetTexture(0,blurHistory);
        device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_POINT);
        device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_POINT);
        device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
        device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
        struct ScreenVertex { float x,y,z,rhw; DWORD colour; float u,v; };
        const float left=float(previous.viewport[0])-.5f;
        const float top=float(int(desc.Height)-previous.viewport[1]-previous.viewport[3])-.5f;
        const float right=left+previous.viewport[2],bottom=top+previous.viewport[3];
        const float u0=(left+.5f)/desc.Width,u1=(right+.5f)/desc.Width;
        const float v0=(top+.5f)/desc.Height,v1=(bottom+.5f)/desc.Height;
        const DWORD alpha=(DWORD(opacity)<<24)|0xffffff;
        const ScreenVertex quad[]={{left,top,0,1,alpha,u0,v0},{right,top,0,1,alpha,u1,v0},
            {left,bottom,0,1,alpha,u0,v1},{right,bottom,0,1,alpha,u1,v1}};
        device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
        result=device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(ScreenVertex));
        state=previous;
        applyState();
    }
    IDirect3DSurface9* history=nullptr;
    if(SUCCEEDED(result))result=blurHistory->GetSurfaceLevel(0,&history);
    if(SUCCEEDED(result)) {
        endScene();
        result=device->StretchRect(source,nullptr,history,nullptr,D3DTEXF_NONE);
    }
    blurHistoryReady=SUCCEEDED(result);
    release(history);release(source);
}
#include "PS2PostfxDx.h"

static HRESULT captureRefraction9(IDirect3DSurface9* source,const D3DSURFACE_DESC& description) {
    if(refractionScene9) {
        D3DSURFACE_DESC current{};
        if(FAILED(refractionScene9->GetLevelDesc(0,&current))||current.Width!=description.Width||
            current.Height!=description.Height||current.Format!=description.Format)release(refractionScene9);
    }
    if(!refractionScene9) {
        const HRESULT result=device->CreateTexture(description.Width,description.Height,1,D3DUSAGE_RENDERTARGET,
            description.Format,D3DPOOL_DEFAULT,&refractionScene9,nullptr);
        if(FAILED(result))return result;
    }
    ComPtr<IDirect3DSurface9> destination;
    const HRESULT result=refractionScene9->GetSurfaceLevel(0,destination.GetAddressOf());
    if(FAILED(result))return result;
    endScene();
    return device->StretchRect(source,nullptr,destination.Get(),nullptr,D3DTEXF_NONE);
}

void drawHeatHaze(const CHeatHazeFrame& frame) {
    if(dx11.device){drawHeatHaze11(frame);return;}
    if(!device||environmentCaptureActive||aeroShadowDrawing||!(frame.strength>0)||!(frame.depthNumerator>0))return;
    // A fixed depth plane lets the existing depth buffer reject nearby geometry on D3D9.
    const float depth=frame.depthBias-frame.depthNumerator/55.f;
    if(!(depth>0&&depth<1))return;
    const bool previousScene=inScene;
    if(!ready())return;
    ComPtr<IDirect3DStateBlock9> saved;
    ComPtr<IDirect3DSurface9> source,depthSurface;
    D3DVIEWPORT9 viewport{};
    D3DSURFACE_DESC description{};
    HRESULT result=device->GetDepthStencilSurface(depthSurface.GetAddressOf());
    const auto record=[&](HRESULT value){if(SUCCEEDED(result)&&FAILED(value))result=value;};
    if(SUCCEEDED(result))record(device->GetViewport(&viewport));
    if(SUCCEEDED(result))record(device->GetRenderTarget(0,source.GetAddressOf()));
    if(SUCCEEDED(result))record(source->GetDesc(&description));
    if(SUCCEEDED(result))record(device->CreateStateBlock(D3DSBT_ALL,saved.GetAddressOf()));
    if(SUCCEEDED(result))record(captureRefraction9(source.Get(),description));
    if(SUCCEEDED(result)) {
        record(device->SetVertexShader(nullptr));
        record(device->SetPixelShader(nullptr));
        record(device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1));
        record(device->SetTexture(0,refractionScene9));
        record(device->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0));
        record(device->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE));
        record(device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));
        record(device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE));
        record(device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1));
        record(device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE));
        record(device->SetTextureStageState(0,D3DTSS_RESULTARG,D3DTA_CURRENT));
        record(device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));
        record(device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR));
        record(device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR));
        record(device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE));
        record(device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP));
        record(device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP));
        record(device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE));
        const auto set=[&](D3DRENDERSTATETYPE option,DWORD value){record(device->SetRenderState(option,value));};
        for(auto option:{D3DRS_ZWRITEENABLE,D3DRS_LIGHTING,D3DRS_FOGENABLE,D3DRS_ALPHATESTENABLE,
            D3DRS_ALPHABLENDENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE,
            D3DRS_WRAP0,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS,D3DRS_DITHERENABLE})set(option,0);
        set(D3DRS_CULLMODE,D3DCULL_NONE);
        set(D3DRS_FILLMODE,D3DFILL_SOLID);
        set(D3DRS_MULTISAMPLEMASK,0xffffffffu);
        set(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE);
        set(D3DRS_ZENABLE,D3DZB_TRUE);
        set(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
        const bool stencil=currentDepthHasStencil();
        constexpr DWORD heatBit=0x20;
        set(D3DRS_STENCILENABLE,stencil);
        if(stencil) {
            set(D3DRS_TWOSIDEDSTENCILMODE,FALSE);
            set(D3DRS_STENCILREF,heatBit);
            set(D3DRS_STENCILMASK,heatBit);
            set(D3DRS_STENCILWRITEMASK,heatBit);
            set(D3DRS_STENCILFAIL,D3DSTENCILOP_KEEP);
            set(D3DRS_STENCILZFAIL,D3DSTENCILOP_ZERO);
        }
        if(SUCCEEDED(result)){record(device->BeginScene());inScene=SUCCEEDED(result);}
        if(SUCCEEDED(result)) {
            struct HazeVertex {float x,y,z,rhw,u,v;};
            std::array<HazeVertex,2*(HeatHazeMaxColumns+1)> strip;
            const float left=float(viewport.X),top=float(viewport.Y),w=float(viewport.Width),h=float(viewport.Height);
            const float z=viewport.MinZ+depth*(viewport.MaxZ-viewport.MinZ);
            HeatHazeMesh(frame,int(viewport.Width),int(viewport.Height),
                [&](const CHeatHazeVertex* vertices,unsigned count) {
                    if(count<3||count>strip.size()||FAILED(result))return;
                    for(unsigned i=0;i<count;++i) {
                        const auto& v=vertices[i];
                        const float u=left+std::clamp(v.u*w,.5f,w-.5f);
                        const float t=top+std::clamp((1.f-v.v)*h,.5f,h-.5f);
                        strip[i]={left+v.x*w-.5f,top+(1.f-v.y)*h-.5f,z,1.f,
                            u/description.Width,t/description.Height};
                    }
                    if(stencil) {
                        set(D3DRS_COLORWRITEENABLE,0);
                        set(D3DRS_STENCILFUNC,D3DCMP_ALWAYS);
                        set(D3DRS_STENCILPASS,D3DSTENCILOP_REPLACE);
                        record(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,count-2,strip.data(),sizeof(HazeVertex)));
                        set(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE);
                        set(D3DRS_STENCILFUNC,D3DCMP_EQUAL);
                        set(D3DRS_STENCILPASS,D3DSTENCILOP_ZERO);
                    }
                    record(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,count-2,strip.data(),sizeof(HazeVertex)));
                });
        }
        record(saved->Apply());
    }
    if(previousScene&&!inScene) {
        const HRESULT resumed=device->BeginScene();
        record(resumed);
        inScene=SUCCEEDED(resumed);
    } else if(!previousScene)endScene();
    if(FAILED(result)&&result!=D3DERR_NOTFOUND)
        diagnostic="Direct3D 9 heat haze failed (HRESULT "+std::to_string(static_cast<unsigned long>(result))+").";
}

void setUnderwater(const CUnderwaterFrame& settings) {
    underwaterFrame=settings;
}

void drawUnderwater(const CUnderwaterFrame& settings) {
    if(dx11.device){
        if(settings.enabled&&settings.immersion>0&&ready11())drawUnderwater11(settings);
        return;
    }
    if(!device||!settings.enabled||settings.immersion<=0.0f)return;
    const bool previousScene=inScene;
    if(!ready())return;
    IDirect3DStateBlock9* previousState=nullptr;
    IDirect3DSurface9* source=nullptr;
    D3DVIEWPORT9 viewport{};D3DSURFACE_DESC description{};
    HRESULT result=device->CreateStateBlock(D3DSBT_ALL,&previousState);
    const auto record=[&](HRESULT value){if(SUCCEEDED(result)&&FAILED(value))result=value;};
    if(SUCCEEDED(result))record(previousState->Capture());
    if(SUCCEEDED(result))record(device->GetViewport(&viewport));
    if(SUCCEEDED(result))record(device->GetRenderTarget(0,&source));
    if(SUCCEEDED(result))record(source->GetDesc(&description));
    if(SUCCEEDED(result)&&!underwaterRippleShader) {
        constexpr const char* shader=R"HLSL(
sampler2D sceneTexture:register(s0);
float4 parameters:register(c0);
float4 colorGain:register(c1);
float4 viewportUv:register(c2);
float4 lavaFog:register(c3);
float4 PSMain(float2 uv:TEXCOORD0):COLOR0 {
 float rasterY=uv.y*448.0,strip=floor(rasterY/24.0)*24.0;
 float wave=lerp(sin(strip*.04+parameters.x*1.5),sin((strip+24.0)*.04+parameters.x*1.5),frac(rasterY/24.0));
 float2 displacement=float2(wave*(4.0/640.0),0.0);
 float moltenFlow=0.0;
 if(lavaFog.a>0.0) {
  float2 flow=uv*float2(7.0,5.0);
  float first=sin(flow.x+1.2*sin(flow.y*.8-parameters.x*.24)+parameters.x*.18);
  float second=cos(flow.y+sin(flow.x*.65+parameters.x*.16)-parameters.x*.21);
  moltenFlow=.5+.5*first*second;
  displacement=float2(first*.0035,second*.0025);
 }
 uv.x=clamp(uv.x+displacement.x*parameters.y,parameters.z*.5,1.0-parameters.z*.5);
 uv.y=saturate(uv.y+displacement.y*parameters.y);
 float4 color=tex2D(sceneTexture,uv*viewportUv.xy+viewportUv.zw);
 color.rgb*=lerp(float3(1,1,1),colorGain.rgb,parameters.y);
 color.rgb*=parameters.w;
 color.rgb=lerp(color.rgb,lavaFog.rgb,lavaFog.a*parameters.y);
 if(lavaFog.a>0.0)color.rgb+=float3(.10,.017,.0015)*moltenFlow*parameters.y;
 return color;
}
)HLSL";
        ID3DBlob* code=nullptr;ID3DBlob* errors=nullptr;
        record(VcsD3DCompile(shader,std::strlen(shader),"SA underwater ripple",nullptr,nullptr,
            "PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors));
        if(SUCCEEDED(result))record(device->CreatePixelShader(
            static_cast<const DWORD*>(code->GetBufferPointer()),&underwaterRippleShader));
        if(errors)diagnostic=std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize());
        release(code);release(errors);
    }
    if(SUCCEEDED(result))record(captureRefraction9(source,description));
    if(SUCCEEDED(result)) {
        record(device->SetVertexShader(nullptr));record(device->SetPixelShader(underwaterRippleShader));
        record(device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1));record(device->SetTexture(0,refractionScene9));
        record(device->SetTexture(1,nullptr));
        for(const auto& setting:std::array<std::pair<D3DRENDERSTATETYPE,DWORD>,14>{{
            {D3DRS_ZENABLE,FALSE},{D3DRS_ZWRITEENABLE,FALSE},{D3DRS_LIGHTING,FALSE},{D3DRS_FOGENABLE,FALSE},
            {D3DRS_ALPHATESTENABLE,FALSE},{D3DRS_ALPHABLENDENABLE,FALSE},{D3DRS_SCISSORTESTENABLE,FALSE},
            {D3DRS_STENCILENABLE,FALSE},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_FILLMODE,D3DFILL_SOLID},
            {D3DRS_SRGBWRITEENABLE,FALSE},{D3DRS_CLIPPLANEENABLE,0},{D3DRS_WRAP0,0},
            {D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE}}})
            record(device->SetRenderState(setting.first,setting.second));
        record(device->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0));
        record(device->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE));
        record(device->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffff));
        record(device->SetRenderState(D3DRS_DITHERENABLE,FALSE));
        record(device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR));
        record(device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR));
        record(device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE));
        record(device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP));
        record(device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP));
        record(device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE));
        const std::array<float,4> parameters{settings.gameSeconds,std::clamp((settings.immersion-.535f)/.465f,0.0f,1.0f),
            1.0f/float(std::max<DWORD>(1,viewport.Width)),std::max(.04f,1.0f-settings.cameraDepth/90.0f)};
        const std::array<float,4> gain{settings.colorGain[0],settings.colorGain[1],settings.colorGain[2],1};
        record(device->SetPixelShaderConstantF(0,parameters.data(),1));
        record(device->SetPixelShaderConstantF(1,gain.data(),1));
        const std::array<float,4> viewportUv{float(viewport.Width)/description.Width,float(viewport.Height)/description.Height,
            float(viewport.X)/description.Width,float(viewport.Y)/description.Height};
        record(device->SetPixelShaderConstantF(2,viewportUv.data(),1));
        const std::array<float,4> lavaFog{settings.fogColor[0],settings.fogColor[1],settings.fogColor[2],
            settings.lava?.48f:0.0f};
        record(device->SetPixelShaderConstantF(3,lavaFog.data(),1));
        if(SUCCEEDED(result)){record(device->BeginScene());if(SUCCEEDED(result))inScene=true;}
        struct RippleVertex{float x,y,z,rhw,u,v;};
        const float left=float(viewport.X)-.5f,top=float(viewport.Y)-.5f;
        const float right=left+viewport.Width,bottom=top+viewport.Height;
        const RippleVertex quad[]{{left,top,0,1,0,0},{right,top,0,1,1,0},{left,bottom,0,1,0,1},{right,bottom,0,1,1,1}};
        if(SUCCEEDED(result))record(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(RippleVertex)));
    }
    if(previousState)record(previousState->Apply());
    if(previousScene&&!inScene){const HRESULT value=device->BeginScene();record(value);if(SUCCEEDED(value))inScene=true;}
    else if(!previousScene)endScene();
    release(previousState);release(source);
    if(FAILED(result))diagnostic="Underwater Direct3D scene refraction failed (HRESULT "+
        std::to_string(static_cast<unsigned long>(result))+").";
}

#include "FxaaDx.h"

void drawScreenDroplets(bool enabled,float gameSeconds,std::uint32_t waterSerial,
    std::uint32_t bloodSerial,float waterStrength,float bloodStrength,
    const CScreenDropletCamera& camera,bool lightweight,const RgbaImage* lensAtlas) {
    if(dx11.device) {
        const bool optical=enabled&&camera.ultraHigh&&!lightweight;
        const int width=state.viewport[2],height=state.viewport[3];
        screenDropletPlayback.advance(optical,gameSeconds,waterSerial,bloodSerial,waterStrength,bloodStrength,
            camera,width,height);
        if(optical&&(screenDropletPlayback.simulation().count()||screenDropletPlayback.simulation().trailCount()))
            drawLens11(screenDropletPlayback.simulation(),lensAtlas);
        return;
    }
    if(!enabled||!device) {
        screenDropletPlayback.advance(false,gameSeconds,waterSerial,bloodSerial,
            waterStrength,bloodStrength,camera,1,1);
        return;
    }
    if(!ready())return;
    const int width=state.viewport[2],height=state.viewport[3];
    if(width<=0||height<=0||width>8192||height>8192)return;
    screenDropletPlayback.advance(true,gameSeconds,waterSerial,bloodSerial,
        waterStrength,bloodStrength,camera,width,height);
    const auto& simulation=screenDropletPlayback.simulation();
    if(simulation.count()==0)return;
    if(simulation.count()==simulation.emissiveCount())lightweight=true;
    const bool ultra=camera.ultraHigh&&!lightweight&&compileUltraDroplet();

    IDirect3DSurface9* source=nullptr;
    IDirect3DSurface9* target=nullptr;
    IDirect3DStateBlock9* previous=nullptr;
    D3DSURFACE_DESC description{};
    HRESULT result=device->GetRenderTarget(0,&source);
    if(SUCCEEDED(result))result=source->GetDesc(&description);
    if(!lightweight&&SUCCEEDED(result)&&screenDropletCapture) {
        D3DSURFACE_DESC currentDescription{};
        if(FAILED(screenDropletCapture->GetLevelDesc(0,&currentDescription))||
            currentDescription.Width!=description.Width||currentDescription.Height!=description.Height||
            currentDescription.Format!=description.Format)release(screenDropletCapture);
    }
    if(!lightweight&&SUCCEEDED(result)&&!screenDropletCapture)
        result=device->CreateTexture(description.Width,description.Height,1,D3DUSAGE_RENDERTARGET,
            description.Format,D3DPOOL_DEFAULT,&screenDropletCapture,nullptr);
    if(!lightweight&&SUCCEEDED(result))result=screenDropletCapture->GetSurfaceLevel(0,&target);
    if(!lightweight&&SUCCEEDED(result)) {
        endScene();
        result=device->StretchRect(source,nullptr,target,nullptr,D3DTEXF_NONE);
    }
    const auto upload=[&](IDirect3DTexture9*& texture,const auto& pixels,unsigned height) {
        HRESULT status=device->CreateTexture(64,height,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&texture,nullptr);
        if(FAILED(status))return status;
        D3DLOCKED_RECT locked{};
        status=texture->LockRect(0,&locked,nullptr,0);
        if(SUCCEEDED(status)) {
            for(unsigned y=0;y<height;++y) {
                auto* row=reinterpret_cast<DWORD*>(static_cast<unsigned char*>(locked.pBits)+
                    std::size_t(y)*std::size_t(locked.Pitch));
                for(unsigned x=0;x<64;++x) {
                    const auto* p=pixels.data()+(y*64+x)*4;
                    row[x]=D3DCOLOR_ARGB(p[3],p[0],p[1],p[2]);
                }
            }
            status=texture->UnlockRect(0);
        }
        if(FAILED(status))release(texture);
        return status;
    };
    if(SUCCEEDED(result)&&!screenDropletMask)
        result=upload(screenDropletMask,ScreenDropletMask(),64);
    if(SUCCEEDED(result)&&simulation.emissiveCount()&&!screenDropletGlow)
        result=upload(screenDropletGlow,EmissiveDropletAtlas(),128);
    if(SUCCEEDED(result))result=device->CreateStateBlock(D3DSBT_ALL,&previous);
    if(SUCCEEDED(result))result=previous->Capture();
    if(SUCCEEDED(result)&&ready()) {
        const int top=int(description.Height)-state.viewport[1]-height;
        const int left=state.viewport[0];
        const RECT clipping{std::max(0,left),std::max(0,top),
            std::min(int(description.Width),left+width),std::min(int(description.Height),top+height)};
        const D3DVIEWPORT9 fullViewport{0,0,description.Width,description.Height,0,1};
        device->SetViewport(&fullViewport);
        device->SetScissorRect(&clipping);
        device->SetVertexShader(nullptr);device->SetPixelShader(nullptr);
        device->SetRenderState(D3DRS_ZENABLE,FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
        device->SetRenderState(D3DRS_LIGHTING,FALSE);
        device->SetRenderState(D3DRS_FOGENABLE,FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);
        device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
        device->SetRenderState(D3DRS_SHADEMODE,D3DSHADE_GOURAUD);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
        device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
        device->SetRenderState(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED|
            D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_ALPHA);
        device->SetRenderState(D3DRS_STENCILENABLE,FALSE);
        device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
        device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
        device->SetTexture(0,screenDropletMask);
        device->SetTexture(1,lightweight?nullptr:screenDropletCapture);
        for(DWORD stage=0;stage<(lightweight?1u:2u);++stage) {
            device->SetSamplerState(stage,D3DSAMP_MINFILTER,stage?D3DTEXF_LINEAR:D3DTEXF_POINT);
            device->SetSamplerState(stage,D3DSAMP_MAGFILTER,stage?D3DTEXF_LINEAR:D3DTEXF_POINT);
            device->SetSamplerState(stage,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
            device->SetSamplerState(stage,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
            device->SetSamplerState(stage,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
            device->SetTextureStageState(stage,D3DTSS_TEXCOORDINDEX,stage);
            device->SetTextureStageState(stage,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
            device->SetTextureStageState(stage,D3DTSS_COLOROP,D3DTOP_MODULATE);
            device->SetTextureStageState(stage,D3DTSS_COLORARG1,D3DTA_TEXTURE);
            device->SetTextureStageState(stage,D3DTSS_COLORARG2,stage?D3DTA_CURRENT:D3DTA_DIFFUSE);
            device->SetTextureStageState(stage,D3DTSS_ALPHAOP,D3DTOP_MODULATE);
            device->SetTextureStageState(stage,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
            device->SetTextureStageState(stage,D3DTSS_ALPHAARG2,stage?D3DTA_CURRENT:D3DTA_DIFFUSE);
        }
        const DWORD disabledStage=lightweight?1u:2u;
        device->SetTextureStageState(disabledStage,D3DTSS_COLOROP,D3DTOP_DISABLE);
        device->SetTextureStageState(disabledStage,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
        struct DropVertex {float x,y,z,rhw;DWORD tint;float maskU,maskV,sceneU,sceneV;};
        std::vector<DropVertex> draws,opticalDraws,glowDraws;
        glowDraws.reserve(simulation.emissiveCount()*6);
        draws.reserve(simulation.count()*6);
        if(ultra)opticalDraws.reserve(simulation.count()*6);
        constexpr int order[6]={0,1,2,2,3,0};
        for(const auto& drop:simulation.droplets())if(drop.active&&drop.color[3]) {
            if(drop.emissive()) {
                const auto quad=EmissiveDropletQuad(drop,height);
                const auto fade=drop.color[3];
                const DWORD tint=D3DCOLOR_ARGB(fade,fade,fade,fade);
                for(int index:order) {
                    const auto& point=quad[std::size_t(index)];
                    glowDraws.push_back({float(left)+point.x-.5f,float(top)+point.y-.5f,0,1,tint,
                        point.maskU,point.maskV,0,0});
                }
                continue;
            }
            const auto quad=ScreenDropletQuad(drop,width,height);
            const auto color=ScreenDropletOverlayColor(drop);
            const DWORD tint=lightweight?D3DCOLOR_COLORVALUE(color[0],color[1],color[2],color[3]):
                D3DCOLOR_ARGB(drop.color[3],drop.color[0],drop.color[1],drop.color[2]);
            const bool optical=ultra&&drop.liquid==eScreenLiquid::Water;
            auto& batch=optical?opticalDraws:draws;
            const auto append=[&](const CScreenDropletVertex& vertex,DWORD vertexTint,
                bool viewportSample) {
                const float sampleU=viewportSample?vertex.x/float(width):vertex.sceneU;
                const float sampleV=viewportSample?1.0f-vertex.y/float(height):vertex.sceneV;
                batch.push_back({float(left)+vertex.x-.5f,float(top)+vertex.y-.5f,0,1,vertexTint,
                    vertex.maskU,vertex.maskV,
                    (float(left)+sampleU*width)/float(description.Width),
                    (float(top)+(1.0f-sampleV)*height)/float(description.Height)});
            };
            std::array<CScreenDropletVertex,4> trail{};
            if(optical&&UltraDropletTrailQuad(drop,width,height,trail)) {
                const DWORD trailTint=D3DCOLOR_ARGB(unsigned(drop.color[3]*.48f),255,255,255);
                for(int index:order)append(trail[std::size_t(index)],trailTint,true);
            }
            for(int index:order) {
                const auto& vertex=quad[std::size_t(index)];
                append(vertex,tint,optical);
            }
        }
        if(!opticalDraws.empty()) {
            device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX2);
            result=device->SetPixelShader(screenDropletUltraShader);
            if(SUCCEEDED(result))result=device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,
                UINT(opticalDraws.size()/3),opticalDraws.data(),sizeof(DropVertex));
            device->SetPixelShader(nullptr);
        }
        if(!draws.empty()) {
            device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX2);
            if(SUCCEEDED(result))result=device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(draws.size()/3),draws.data(),sizeof(DropVertex));
        }
        if(!glowDraws.empty()&&SUCCEEDED(result)) {
            device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
            device->SetTexture(0,screenDropletGlow);
            device->SetTexture(1,nullptr);
            device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
            device->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
            device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
            device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
            device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX2);
            result=device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(glowDraws.size()/3),glowDraws.data(),sizeof(DropVertex));
        }
        previous->Apply();
    }
    release(previous);release(target);release(source);
    if(FAILED(result))diagnostic="Screen droplet drawing failed (HRESULT "+
        std::to_string(static_cast<unsigned long>(result))+").";
}
bool captureFrame(std::vector<uint8_t>& rgba, int& width, int& height, std::string& error) {
    if(dx11.device) {
        const HRESULT result=dx11.capture(rgba,width,height);
        error=FAILED(result)?"Could not read the Direct3D 11 back buffer.":"";
        return SUCCEEDED(result);
    }
    if (!device) { error="Direct3D device is unavailable."; return false; }
    endScene();
    IDirect3DSurface9* source=nullptr;
    IDirect3DSurface9* resolved=nullptr;
    IDirect3DSurface9* copy=nullptr;
    D3DSURFACE_DESC description{};
    HRESULT hr=device->GetRenderTarget(0,&source);
    if (SUCCEEDED(hr)) hr=source->GetDesc(&description);
    if (SUCCEEDED(hr) && (description.Width==0 || description.Height==0 ||
        uint64_t(description.Width)*description.Height>67108864 ||
        (description.Format!=D3DFMT_X8R8G8B8 && description.Format!=D3DFMT_A8R8G8B8))) hr=E_FAIL;
    if (SUCCEEDED(hr)) hr=device->CreateOffscreenPlainSurface(description.Width,description.Height,
        description.Format,D3DPOOL_SYSTEMMEM,&copy,nullptr);
    if (SUCCEEDED(hr)&&description.MultiSampleType!=D3DMULTISAMPLE_NONE) {
        hr=device->CreateRenderTarget(description.Width,description.Height,description.Format,
            D3DMULTISAMPLE_NONE,0,FALSE,&resolved,nullptr);
        if(SUCCEEDED(hr))hr=device->StretchRect(source,nullptr,resolved,nullptr,D3DTEXF_NONE);
    }
    if (SUCCEEDED(hr)) hr=device->GetRenderTargetData(resolved?resolved:source,copy);
    D3DLOCKED_RECT lock{};
    if (SUCCEEDED(hr)) hr=copy->LockRect(&lock,nullptr,D3DLOCK_READONLY);
    if (SUCCEEDED(hr)) {
        width=int(description.Width);height=int(description.Height);
        rgba.resize(size_t(width)*size_t(height)*4);
        for (int y=0;y<height;++y) {
            const auto* row=static_cast<const uint8_t*>(lock.pBits)+size_t(y)*size_t(lock.Pitch);
            for (int x=0;x<width;++x) {
                const size_t output=(size_t(y)*size_t(width)+size_t(x))*4;
                rgba[output]=row[x*4+2];rgba[output+1]=row[x*4+1];
                rgba[output+2]=row[x*4];rgba[output+3]=255;
            }
        }
        copy->UnlockRect();
    }
    release(copy);release(resolved);release(source);
    if (FAILED(hr)) {error="Could not capture the Direct3D frame (HRESULT "+std::to_string(static_cast<unsigned long>(hr))+").";return false;}
    error.clear();return true;
}
bool beginSurface(bool vcs,eShaderKind kind,bool texture,int mode,int prelight,
    const float* ambient,const float* directional,const float* fog,const float* sunDirectionValue,float start,float end,
    int consoleProfile,const float* cameraView,const float* consoleAmbient,
    const float* consoleEmissive,float textureScale,float environmentStrength,bool aeroUltra) {
    surface=nullptr;
    if(!active())return false;
    std::array<float,3> underwaterFog{};
    if(underwaterFrame.enabled&&underwaterFrame.immersion>0&&!environmentCaptureActive) {
        const float amount=underwaterFrame.immersion;
        start+=(std::min(start,underwaterFrame.fogStart)-start)*amount;
        end+=(std::min(end,underwaterFrame.fogEnd)-end)*amount;
        for(unsigned axis=0;axis<3;++axis)underwaterFog[axis]=fog[axis]+(underwaterFrame.fogColor[axis]-fog[axis])*amount;
        fog=underwaterFog.data();
    }
    const bool ps2=consoleProfile==2;
    Shader& s=surfaceShader(kind,consoleProfile);
    const bool ultraSurface=aeroUltra&&consoleProfile<0&&(dx11.device||compileAeroUltraHigh());
    if(dx11.device) {
        s.neo=consoleProfile==4;
        s.psp=consoleProfile==3;s.ps2=ps2;
        surfaceKind11=kind;surfaceVcs11=vcs;
    }
    if(!dx11.device&&!ultraSurface&&!compileSurface(s,vcs,kind,consoleProfile))throw std::runtime_error(diagnostic);
    aeroDetail11(0);
    surface=ultraSurface?&aeroUltraHighShader:&s;surfaceUsesTexture=texture;
    surfaceDualTexture=0;constants[56]=0.0f;
    constants[138]=0.0f;
    std::copy_n(ambient,3,constants.begin()+32);std::copy_n(directional,3,constants.begin()+36);std::copy_n(fog,3,constants.begin()+40);
    constants[44]=start;constants[45]=end;constants[46]=texture?1.f:0.f;constants[47]=float(mode);constants[48]=float(prelight);
    constants[49]=1.0f;
    if(cameraView&&((ultraSurface&&kind!=eShaderKind::Vehicle&&kind!=eShaderKind::Generic)||(dx11.device&&consoleProfile<0&&
            (kind==eShaderKind::World||kind==eShaderKind::Pedestrian||kind==eShaderKind::Vegetation)))) {
        for(int axis=0;axis<3;++axis)
            constants[52+axis]=cameraView[axis]*sunDirectionValue[0]+cameraView[4+axis]*sunDirectionValue[1]+
                cameraView[8+axis]*sunDirectionValue[2];
    } else std::copy_n(sunDirectionValue,3,constants.begin()+52);
    constants[55]=0.0f;
    if(s.neo) {
        const bool vehicle=kind==eShaderKind::Vehicle;
        constants[76]=vehicle?1.f:0.f;
        constants[77]=vehicle?float(DebugGraphics.vehicle):kind==eShaderKind::World?float(DebugGraphics.world):0.f;
        constants[78]=kind==eShaderKind::Pedestrian&&DebugGraphics.rimLight?DebugGraphics.rimStrength:0.f;
        constants[79]=DebugGraphics.glassCars?1.f:0.f;
        constants[80]=DebugGraphics.reflectLight?1.f:0.f;
        constants[81]=DebugGraphics.flipReflection?1.f:0.f;
        constants[82]=DebugGraphics.paintReflection?1.f:0.f;
        constants[83]=DebugGraphics.showReflection?1.f:0.f;
    } else if(s.psp) {
        std::fill(constants.begin()+76,constants.end(),0.0f);
        std::copy_n(consoleAmbient?consoleAmbient:ambient,3,constants.begin()+80);
        if(consoleEmissive)std::copy_n(consoleEmissive,3,constants.begin()+84);
        constants[83]=textureScale;
        const Matrix identityView=identity();
        const float* view=cameraView?cameraView:identityView.data();
        for(size_t axis=0;axis<3;++axis) {
            constants[88+axis]=view[axis];
            constants[92+axis]=-view[8+axis];
        }
        constants[97]=1.0f;
        constants[99]=environmentStrength;
        const auto fogParameters=PspFogParameters(end,start);
        constants[45]=fogParameters.farClip;
        constants[118]=fogParameters.slope;
    } else if(s.ps2) {
        std::fill(constants.begin()+76,constants.end(),0.0f);
        std::fill(constants.begin()+76,constants.begin()+80,1.0f);
        std::fill(constants.begin()+84,constants.begin()+88,255.0f);
        for(size_t axis=0;axis<3;++axis) {
            constants[88+axis]=ambient[axis]*255.0f;
            constants[92+axis]=directional[axis]*255.0f;
        }
        const auto fogParameters=Ps2FogParameters(start,end);
        constants[96]=fogParameters.slope;
        constants[97]=fogParameters.intercept;
        constants[98]=fogParameters.enabled?1.0f:0.0f;
        constants[100]=1.0f;
        constants[105]=1.0f;
        constants[133]=1.0f;
        constants[134]=1.0f;
    }
    if(ultraSurface) {
        constants[132]=kind==eShaderKind::Pedestrian?1.0f:0.0f;
        constants[133]=0.0f;
    }
    return true;
}
void endSurface() {
    surface=nullptr;
    surfaceDualTexture=0;
    surfaceTessellationRequested11=false;
    preparedWorldGeometry11=false;
    aeroDetail11(0);
}

bool prepareUltraLowParticle(eUltraLowParticleMaterial material) {
    const size_t index=size_t(material);
    if(!device||index==0||index>=ultraLowMaterialCount)return false;
    auto& shader=ultraLowParticleShaders[index];
    if(ultraLowParticleAttempted[index])return shader!=nullptr;
    ultraLowParticleAttempted[index]=true;
    const auto value=std::to_string(index);
    const D3D_SHADER_MACRO macros[]={{"REVCS_PARTICLE_MATERIAL",value.c_str()},{nullptr,nullptr}};
    const auto source=UltraLowParticleFragmentSource(true);
    ID3DBlob *code=nullptr,*errors=nullptr;
    HRESULT hr=VcsD3DCompile(source.data(),source.size(),"Ultra [Low] particles",
        macros,nullptr,"main","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(SUCCEEDED(hr)&&code)hr=device->CreatePixelShader(
        static_cast<const DWORD*>(code->GetBufferPointer()),&shader);
    if(FAILED(hr))diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),
        errors->GetBufferSize()):"Could not create the Ultra [Low] particle shader.";
    release(code);release(errors);
    return shader!=nullptr;
}

void drawUltraLowParticle(eUltraLowParticleMaterial material,const CUltraLowParticleQuad& quad) {
    const auto shader=ultraLowParticleShaders[size_t(material)];
    if(!shader||(!inScene&&!ready()))return;
    std::array<Vertex,4> vertices;
    const DWORD tint=color(quad.tint[0],quad.tint[1],quad.tint[2],quad.tint[3]);
    constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
    for(size_t i=0;i<vertices.size();++i) {
        const auto& point=quad.vertices[i];
        vertices[i].x=point.x;vertices[i].y=point.y;vertices[i].z=point.z;
        vertices[i].color=tint;vertices[i].u=uv[i][0];vertices[i].v=uv[i][1];
    }
    applyState();
    const float parameters[4]={quad.parameters[0],quad.parameters[1],quad.parameters[2],0};
    device->SetPixelShader(shader);
    device->SetPixelShaderConstantF(0,parameters,1);
    check(device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN,2,vertices.data(),sizeof(Vertex)),"Ultra [Low] particle");
    device->SetPixelShader(nullptr);
}

bool compilePs2CloudShader() {
    if(ps2CloudShader.attempted)return ps2CloudShader.vertex&&ps2CloudShader.pixel;
    ps2CloudShader.attempted=true;
    ID3DBlob* vertex=nullptr;
    ID3DBlob* fragment=nullptr;
    ID3DBlob* errors=nullptr;
    const auto size=std::strlen(VcsPs2CloudHlsl);
    HRESULT hr=VcsD3DCompile(VcsPs2CloudHlsl,size,"Native PS2 clouds",nullptr,nullptr,
        "VSMain","vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vertex,&errors);
    if(FAILED(hr)) {
        diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):
            "Native PS2 cloud Direct3D vertex compilation failed";
        release(errors);release(vertex);return false;
    }
    release(errors);
    hr=VcsD3DCompile(VcsPs2CloudHlsl,size,"Native PS2 clouds",nullptr,nullptr,
        "PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&fragment,&errors);
    if(FAILED(hr)) {
        diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):
            "Native PS2 cloud Direct3D pixel compilation failed";
        release(errors);release(vertex);release(fragment);return false;
    }
    release(errors);
    hr=device->CreateVertexShader(static_cast<const DWORD*>(vertex->GetBufferPointer()),&ps2CloudShader.vertex);
    if(SUCCEEDED(hr))hr=device->CreatePixelShader(static_cast<const DWORD*>(fragment->GetBufferPointer()),&ps2CloudShader.pixel);
    release(vertex);release(fragment);
    if(FAILED(hr)) {
        diagnostic="Native PS2 cloud Direct3D shader creation failed";
        release(ps2CloudShader.vertex);release(ps2CloudShader.pixel);return false;
    }
    return true;
}

bool beginPs2Clouds() {
    if(!device||ps2CloudActive||!compilePs2CloudShader())return false;
    ps2CloudPreviousSurface=surface;
    ps2CloudPreviousUsesTexture=surfaceUsesTexture;
    ps2CloudPreviousDualTexture=surfaceDualTexture;
    surface=&ps2CloudShader;
    surfaceUsesTexture=true;
    surfaceDualTexture=0;
    ps2CloudActive=true;
    return true;
}

void endPs2Clouds() {
    if(!ps2CloudActive)return;
    surface=ps2CloudPreviousSurface;
    surfaceUsesTexture=ps2CloudPreviousUsesTexture;
    surfaceDualTexture=ps2CloudPreviousDualTexture;
    ps2CloudPreviousSurface=nullptr;
    ps2CloudPreviousUsesTexture=false;
    ps2CloudPreviousDualTexture=0;
    ps2CloudActive=false;
}

bool compileWaterShader(Shader& shader,bool high,bool lava) {
    if(shader.attempted)return shader.vertex&&shader.pixel;
    shader.attempted=true;
    ID3DBlob* vertex=nullptr;
    ID3DBlob* fragment=nullptr;
    ID3DBlob* errors=nullptr;
    // Reserve the high-detail variant for SM3 devices with a sufficiently large program budget.
    const bool compact=(high||lava)&&deviceCapabilities.MaxPixelShader30InstructionSlots<1024;
    const D3D_SHADER_MACRO defines[]={
        {"REVCS_WATER_HIGH",high&&!lava?"1":"0"},
        {"REVCS_WATER_LAVA",lava?"1":"0"},
        {"REVCS_WATER_COMPACT",compact?"1":"0"},
        {nullptr,nullptr}
    };
    const auto size=std::strlen(AeroWaterHlsl);
    HRESULT hr=VcsD3DCompile(AeroWaterHlsl,size,"Aero water",defines,nullptr,
        "VSMain","vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vertex,&errors);
    if(FAILED(hr)) {
        diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):
            "Aero water Direct3D vertex compilation failed";
        release(errors);release(vertex);return false;
    }
    release(errors);
    hr=VcsD3DCompile(AeroWaterHlsl,size,"Aero water",defines,nullptr,
        "PSMain","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&fragment,&errors);
    if(FAILED(hr)) {
        diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):
            "Aero water Direct3D pixel compilation failed";
        release(errors);release(vertex);release(fragment);return false;
    }
    release(errors);
    hr=device->CreateVertexShader(static_cast<const DWORD*>(vertex->GetBufferPointer()),&shader.vertex);
    if(SUCCEEDED(hr))hr=device->CreatePixelShader(static_cast<const DWORD*>(fragment->GetBufferPointer()),&shader.pixel);
    release(vertex);release(fragment);
    if(FAILED(hr)) {
        diagnostic="Aero water Direct3D shader creation failed";
        release(shader.vertex);release(shader.pixel);return false;
    }
    return true;
}

bool beginWater(const WaterSettings& settings) {
    if(directGameplayRendering())return false;
    waterScene11=false;
    aeroWaterShader=&waterShaders[settings.lava?2:settings.ultraHigh?1:0];
    if(!dx11.device&&(!device||!compileWaterShader(*aeroWaterShader,settings.ultraHigh,settings.lava)))return false;
    const bool validReaction=settings.reactionPixels&&settings.reactionWidth>0&&settings.reactionHeight>0&&
        settings.reactionWidth<=256&&settings.reactionHeight<=256;
    if(dx11.device&&validReaction){
        auto& t=dx11.reaction;
        if(t.width!=UINT(settings.reactionWidth)||t.height!=UINT(settings.reactionHeight))
            check(dx11.texture(t,UINT(settings.reactionWidth),UINT(settings.reactionHeight),1),"Direct3D 11 water reaction texture");
        dx11.context->UpdateSubresource(t.resource.Get(),0,nullptr,settings.reactionPixels,t.width*4,0);
    }
    if(!dx11.device&&validReaction) {
        if(!waterReactionTexture) {
            HRESULT hr=device->CreateTexture(UINT(settings.reactionWidth),UINT(settings.reactionHeight),1,0,
                D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&waterReactionTexture,nullptr);
            if(FAILED(hr))diagnostic="Could not allocate Aero water reaction texture";
        }
        if(waterReactionTexture) {
            D3DLOCKED_RECT locked{};
            if(SUCCEEDED(waterReactionTexture->LockRect(0,&locked,nullptr,0))) {
                for(int row=0;row<settings.reactionHeight;++row)
                    std::memcpy(static_cast<uint8_t*>(locked.pBits)+size_t(row)*locked.Pitch,
                        settings.reactionPixels+size_t(row)*size_t(settings.reactionWidth)*4,
                        size_t(settings.reactionWidth)*4);
                waterReactionTexture->UnlockRect(0);
            }
        }
    }
    const auto copyColor=[&](size_t registerIndex,const std::array<float,3>& color,float scalar) {
        const size_t offset=registerIndex*4;
        for(size_t i=0;i<3;++i)aeroWaterConstants[offset+i]=color[i];
        aeroWaterConstants[offset+3]=scalar;
    };
    aeroWaterConstants[0]=settings.time;
    aeroWaterConstants[1]=settings.wind;
    aeroWaterConstants[2]=settings.rain;
    aeroWaterConstants[3]=settings.sunVisibility;
    copyColor(1,settings.horizon,settings.fogStart);
    copyColor(2,settings.zenith,settings.fogEnd);
    const bool reactions=validReaction&&(waterReactionTexture||dx11.reaction.view);
    copyColor(3,settings.lower,reactions?1.0f:0.0f);
    copyColor(4,settings.sunDirection,0);
    copyColor(5,settings.sunColor,settings.textured?1.0f:0.0f);
    waterSpectrumTexture=settings.ultraHigh&&!settings.lava?settings.spectrumTexture:0;
    const auto spectral=textures.find(waterSpectrumTexture);
    const bool spectrumReady=spectral!=textures.end()&&(dx11.device?bool(spectral->second.native11.view):spectral->second.object!=nullptr);
    copyColor(6,settings.fogColor,spectrumReady?1.0f:0.0f);
    waterPlanarTexture=settings.ultraHigh&&!settings.lava?settings.reflectionTexture:0;
    const auto planar=textures.find(waterPlanarTexture);
    std::copy(settings.reflectionMatrix.begin(),settings.reflectionMatrix.end(),waterPlanarConstants.begin());
    waterPlanarConstants[16]=planar!=textures.end()&&(dx11.device?bool(planar->second.native11.view):planar->second.object!=nullptr)?1.0f:0.0f;
    waterPlanarConstants[17]=settings.reflectionHeight;
    waterPlanarConstants[18]=0.f;
    waterEnvironmentTexture=settings.environmentTexture;
    copyColor(7,settings.camera,settings.reactionExtent);
    aeroWaterConstants[32]=settings.reactionOriginX;
    aeroWaterConstants[33]=settings.reactionOriginY;
    aeroWaterConstants[34]=reactions?1.0f/std::max(.01f,settings.reactionExtent):0.0f;
    aeroWaterConstants[35]=settings.ultraHigh?1.0f:0.0f;
    aeroWaterConstants[36]=settings.reactionWidth?1.0f/settings.reactionWidth:0;
    aeroWaterConstants[37]=settings.reactionHeight?1.0f/settings.reactionHeight:0;
    aeroWaterConstants[38]=settings.lava?1.0f:0.0f;
    aeroWaterConstants[39]=settings.lavaUltra?1.0f:0.0f;
    copyColor(10,settings.moonDirection,settings.moonVisibility);
    copyColor(11,settings.moonColor,0);
    if(dx11.device&&settings.ultraHigh&&!settings.lava&&!environmentCaptureActive&&!drawingMoon11&&
        (!underwaterFrame.enabled||underwaterFrame.immersion<=0.f)&&ready11()&&
        UnderwaterInverseViewProjection(matrices[1].back().data(),matrices[0].back().data(),
            waterInverseViewProjection11)) {
        copyFrame11(dx11.sceneCopy);
        const bool depthCopied=copyWaterDepth11();
        dx11.bindMain();
        if(depthCopied) {
            ID3D11ShaderResourceView* scene[]={dx11.sceneCopy.view.Get(),waterDepthView11.Get()};
            dx11.context->PSSetShaderResources(4,2,scene);
            dx11.context->PSSetSamplers(4,1,dx11.linearClamp.GetAddressOf());
            waterScene11=true;
        }
    }
    surface=aeroWaterShader;
    surfaceUsesTexture=settings.textured;
    return true;
}

bool beginSoftParticles(const float* projection,const float* view) {
    softParticleFrame11=softParticleMaterial11=false;
    if(directGameplayRendering()||!dx11.device||environmentCaptureActive||!projection||!view||!ready11())return false;
    const float scale=std::hypot(view[0],view[1],view[2]);
    if(!std::isfinite(scale)||scale<.0001f)return false;
    softParticleData11={projection[10],projection[14],1.0f/scale,0,0,0,0,0};
    dx11.context->OMSetRenderTargets(1,dx11.color.GetAddressOf(),dx11.waterReadDepth.Get());
    softParticleFrame11=true;
    return true;
}
bool prepareParticleWind(const std::vector<CParticle>& particles,float seconds,
    const CVector& wind) {
    return softParticleFrame11&&particleFlow11.begin(dx11.device.Get(),dx11.context.Get(),particles,seconds,wind);
}
void setParticleWindIndex(size_t index) {
    softParticleData11[5]=float(index);
    softParticleData11[6]=particleFlow11.ready()&&index<=65535?1.0f:0.0f;
}
void setSoftParticleMaterial(float distance,bool fadeRgb) {
    if(!softParticleFrame11)return;
    softParticleMaterial11=distance>0;
    softParticleData11[3]=std::max(distance,0.0f);
    softParticleData11[4]=fadeRgb?1.0f:0.0f;
}
void endSoftParticles() {
    softParticleFrame11=softParticleMaterial11=false;
    particleFlow11.end(dx11.context.Get());
    if(!dx11.context)return;
    ID3D11ShaderResourceView* empty=nullptr;
    dx11.context->PSSetShaderResources(10,1,&empty);
    dx11.bindMain();
}

void setPoolSurface11(bool enabled) {
    waterPlanarConstants[18]=enabled?1.f:0.f;
}

void endWater() {
    if(waterEnvironmentTexture&&dx11.context) {
        ID3D11ShaderResourceView* empty=nullptr;
        dx11.context->PSSetShaderResources(6,1,&empty);
        waterEnvironmentTexture=0;
    }
    if(waterScene11) {
        ID3D11ShaderResourceView* empty[2]{};
        dx11.context->PSSetShaderResources(4,2,empty);
        dx11.bindMain();
        waterScene11=false;
    }
    if(surface==aeroWaterShader)surface=nullptr;
}
GLuint vehicleEnvironmentTexture() {return environmentTexture;}

bool readVehicleEnvironmentFace(unsigned face,std::vector<uint8_t>& rgba) {
    rgba.clear();
    if(face>=6||!environmentCaptureActive||environmentFaceSize<=0)return false;
    const UINT size=UINT(environmentFaceSize);
    const auto found=textures.find(environmentTexture);
    if(found==textures.end())return false;
    rgba.resize(size_t(size)*size*4);
    const UINT left=(face%3)*size,top=(1-face/3)*size;
    if(dx11.device) {
        auto* resource=found->second.native11.resource.Get();
        if(!resource){rgba.clear();return false;}
        D3D11_TEXTURE2D_DESC desc{};resource->GetDesc(&desc);
        desc.Width=size;desc.Height=size;desc.MipLevels=1;desc.ArraySize=1;
        desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
        ComPtr<ID3D11Texture2D> readback;
        if(FAILED(dx11.device->CreateTexture2D(&desc,nullptr,readback.GetAddressOf()))){rgba.clear();return false;}
        const D3D11_BOX box{left,top,0,left+size,top+size,1};
        dx11.context->CopySubresourceRegion(readback.Get(),0,0,0,0,resource,0,&box);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(dx11.context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped))){rgba.clear();return false;}
        for(UINT row=0;row<size;++row)std::memcpy(rgba.data()+size_t(size-1-row)*size*4,
            static_cast<const uint8_t*>(mapped.pData)+size_t(row)*mapped.RowPitch,size_t(size)*4);
        dx11.context->Unmap(readback.Get(),0);
        return true;
    }
    IDirect3DSurface9* source=nullptr;IDirect3DSurface9* readback=nullptr;
    HRESULT hr=found->second.object?found->second.object->GetSurfaceLevel(0,&source):E_FAIL;
    D3DSURFACE_DESC desc{};
    if(SUCCEEDED(hr))hr=source->GetDesc(&desc);
    if(SUCCEEDED(hr))hr=device->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&readback,nullptr);
    if(SUCCEEDED(hr))hr=device->GetRenderTargetData(source,readback);
    D3DLOCKED_RECT mapped{};
    const RECT rectangle{LONG(left),LONG(top),LONG(left+size),LONG(top+size)};
    if(SUCCEEDED(hr))hr=readback->LockRect(&mapped,&rectangle,D3DLOCK_READONLY);
    if(SUCCEEDED(hr)){
        for(UINT row=0;row<size;++row)for(UINT column=0;column<size;++column){
            const auto* pixel=static_cast<const uint8_t*>(mapped.pBits)+size_t(row)*mapped.Pitch+size_t(column)*4;
            auto* output=rgba.data()+(size_t(size-1-row)*size+column)*4;
            output[0]=pixel[2];output[1]=pixel[1];output[2]=pixel[0];output[3]=pixel[3];
        }
        readback->UnlockRect();
    }
    release(readback);release(source);
    if(FAILED(hr)){rgba.clear();return false;}
    return true;
}

void endVehicleEnvironmentCapture() {
    if(!environmentCaptureActive)return;
    if(dx11.device){
        dx11.bindMain();renderTargetWidth=renderTargetHeight=0;environmentCaptureActive=false;return;
    }
    device->SetTexture(0,nullptr);
    device->SetTexture(1,nullptr);
    device->SetRenderTarget(0,environmentPreviousColor);
    device->SetDepthStencilSurface(environmentPreviousDepth);
    device->SetViewport(&environmentPreviousViewport);
    release(environmentPreviousColor);
    release(environmentPreviousDepth);
    renderTargetWidth=renderTargetHeight=0;
    environmentCaptureActive=false;
}

void releaseVehicleEnvironmentCapture() {
    endVehicleEnvironmentCapture();
    if(device)device->SetTexture(1,nullptr);
    const auto found=textures.find(environmentTexture);
    if(found!=textures.end()) {
        release(found->second.object);
        textures.erase(found);
    }
    if(state.texture==environmentTexture)state.texture=0;
    if(surfaceDualTexture==environmentTexture)surfaceDualTexture=0;
    release(environmentDepth);
    environmentColor11.Reset();environmentDepth11.Reset();
    environmentDepthFormat=D3DFMT_UNKNOWN;
    environmentTexture=0;
    environmentFaceSize=0;
}

GLuint beginVehicleEnvironmentCapture(int requestedSize,std::string& error) {
    if(dx11.device&&!environmentCaptureActive){
        if(!ready()){error="Direct3D 11 environment capture target unavailable.";return 0;}
        const int size=std::clamp(requestedSize,32,256);
        if(size!=environmentFaceSize) {
            releaseVehicleEnvironmentCapture();
            Dx11Texture atlas;
            HRESULT hr=dx11.texture(atlas,size*3,size*2,1,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
            if(SUCCEEDED(hr))hr=dx11.device->CreateRenderTargetView(atlas.resource.Get(),nullptr,environmentColor11.GetAddressOf());
            if(SUCCEEDED(hr))hr=dx11.createDepth(size*3,size*2,environmentDepth11,nullptr);
            if(FAILED(hr)){releaseVehicleEnvironmentCapture();error="Could not allocate Direct3D 11 reflection atlas.";return 0;}
            environmentTexture=nextTexture++;textures[environmentTexture].native11=std::move(atlas);environmentFaceSize=size;
        }
        ID3D11ShaderResourceView* none[2]{};
        dx11.context->PSSetShaderResources(0,2,none);
        dx11.context->PSSetShaderResources(4,1,none);
        dx11.context->OMSetRenderTargets(1,environmentColor11.GetAddressOf(),environmentDepth11.Get());
        renderTargetWidth=size*3;renderTargetHeight=size*2;environmentCaptureActive=true;
        error.clear();return environmentTexture;
    }
    if(!device||environmentCaptureActive) {
        error="Direct3D environment capture is unavailable.";
        return 0;
    }
    if(!ready()) {error="The Direct3D device is unavailable.";return 0;}
    const int size=std::clamp(requestedSize,32,256);
    if(size!=environmentFaceSize) {
        releaseVehicleEnvironmentCapture();
        IDirect3DTexture9* target=nullptr;
        HRESULT result=device->CreateTexture(size*3,size*2,1,D3DUSAGE_RENDERTARGET,
            D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&target,nullptr);
        D3DFORMAT depthFormat=D3DFMT_UNKNOWN;
        if(SUCCEEDED(result)) {
            for(auto format:DirectXDepthFormats) {
                depthFormat=nativeDepthFormat(format);
                result=device->CreateDepthStencilSurface(size*3,size*2,depthFormat,
                    D3DMULTISAMPLE_NONE,0,TRUE,&environmentDepth,nullptr);
                if(SUCCEEDED(result))break;
                release(environmentDepth);
            }
        }
        if(FAILED(result)) {
            release(target);release(environmentDepth);
            error="Direct3D could not allocate the environment render target.";
            return 0;
        }
        environmentDepthFormat=depthFormat;
        environmentTexture=nextTexture++;
        textures[environmentTexture].object=target;
        environmentFaceSize=size;
    }
    IDirect3DSurface9* target=nullptr;
    HRESULT result=device->GetRenderTarget(0,&environmentPreviousColor);
    if(SUCCEEDED(result))result=device->GetDepthStencilSurface(&environmentPreviousDepth);
    if(SUCCEEDED(result))result=device->GetViewport(&environmentPreviousViewport);
    if(SUCCEEDED(result))result=textures[environmentTexture].object->GetSurfaceLevel(0,&target);
    if(SUCCEEDED(result)) {
        device->SetTexture(0,nullptr);device->SetTexture(1,nullptr);
        result=device->SetRenderTarget(0,target);
    }
    if(SUCCEEDED(result))result=device->SetDepthStencilSurface(environmentDepth);
    release(target);
    if(FAILED(result)) {
        if(environmentPreviousColor)device->SetRenderTarget(0,environmentPreviousColor);
        device->SetDepthStencilSurface(environmentPreviousDepth);
        device->SetViewport(&environmentPreviousViewport);
        release(environmentPreviousColor);release(environmentPreviousDepth);
        error="Direct3D could not bind the environment render target.";
        return 0;
    }
    renderTargetWidth=size*3;renderTargetHeight=size*2;
    environmentCaptureActive=true;
    error.clear();
    return environmentTexture;
}

GLuint beginAuxiliaryEnvironmentCapture(unsigned slot,int faceSize,std::string& error) {
    if(slot>=auxiliaryEnvironmentTargets.size()||activeAuxiliaryEnvironment>=0||environmentCaptureActive)return 0;
    if(!ready())return 0;
    auxiliaryEnvironmentTargets[slot].swapActive();
    activeAuxiliaryEnvironment=int(slot);
    const GLuint texture=beginVehicleEnvironmentCapture(faceSize,error);
    if(!texture) {
        auxiliaryEnvironmentTargets[slot].swapActive();
        activeAuxiliaryEnvironment=-1;
    }
    return texture;
}
void endAuxiliaryEnvironmentCapture() {
    if(activeAuxiliaryEnvironment<0)return;
    endVehicleEnvironmentCapture();
    auxiliaryEnvironmentTargets[size_t(activeAuxiliaryEnvironment)].swapActive();
    activeAuxiliaryEnvironment=-1;
}

void setDualTexture(GLuint texture,int mode,float strength,const float* cameraView,
    int faceSize,float scaleU,float scaleV,int uvSet) {
    const auto found=textures.find(texture);
    surfaceDualTexture=found!=textures.end()&&(found->second.object||found->second.native11.view)?texture:0;
    constants[56]=surfaceDualTexture?float(std::clamp(mode,0,4)):0.0f;
    constants[57]=std::isfinite(strength)?std::clamp(strength,0.0f,1.0f):0.0f;
    constants[58]=std::isfinite(scaleU)?scaleU:1.0f;
    constants[59]=std::isfinite(scaleV)?scaleV:1.0f;
    constants[60]=uvSet?1.0f:0.0f;
    constants[61]=float(std::clamp(faceSize,32,256));
    std::array<float,16> camera=identity();
    if(cameraView)std::copy_n(cameraView,16,camera.begin());
    const auto basis=EnvironmentEyeToWorld(camera.data());
    for(size_t axis=0;axis<3;++axis)
        std::copy_n(basis[axis].begin(),3,constants.begin()+64+axis*4);
}

void setSecondaryUv(float u,float v) {state.vertex.u1=u;state.vertex.v1=v;}

void setMaterialEffect(float strength){constants[55]=std::isfinite(strength)?std::clamp(strength,0.f,1.f):0.f;}
void setAeroUltraCloudShadow(const CUltraCloudShadowState* clouds) {
    if(!clouds) {
        ultraCloudTexture11.Reset();ultraCloudView11.Reset();ultraCloudConstants11.Reset();
        release(ultraCloudTexture9);ultraCloudState11={};ultraCloudGeneration=0;return;
    }
    ultraCloudState11={clouds->origin,clouds->projection};
    if(!clouds->enabled||!clouds->initialized) {ultraCloudState11[0][3]=0;return;}
    if(ultraCloudGeneration==clouds->generation)return;
    if(device&&!dx11.device) {
        if(!ultraCloudTexture9&&FAILED(device->CreateTexture(CUltraCloudShadowState::Resolution,
            CUltraCloudShadowState::Resolution,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&ultraCloudTexture9,nullptr))) {
            ultraCloudState11[0][3]=0;return;
        }
        D3DLOCKED_RECT locked{};
        if(FAILED(ultraCloudTexture9->LockRect(0,&locked,nullptr,0))){ultraCloudState11[0][3]=0;return;}
        for(unsigned row=0;row<CUltraCloudShadowState::Resolution;++row)
            std::memcpy(static_cast<uint8_t*>(locked.pBits)+size_t(row)*size_t(locked.Pitch),
                clouds->rgba.data()+row*CUltraCloudShadowState::Resolution*4,
                CUltraCloudShadowState::Resolution*4);
        ultraCloudTexture9->UnlockRect(0);ultraCloudGeneration=clouds->generation;return;
    }
    if(!dx11.device||!dx11.context)return;
    if(!ultraCloudConstants11) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(ultraCloudState11);
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(dx11.device->CreateBuffer(&desc,nullptr,ultraCloudConstants11.GetAddressOf()),"Direct3D 11 cloud shadow constants");
    }
    if(!ultraCloudTexture11) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=CUltraCloudShadowState::Resolution;
        desc.Height=CUltraCloudShadowState::Resolution;desc.MipLevels=1;desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA data{clouds->rgba.data(),desc.Width*4,0};
        check(dx11.device->CreateTexture2D(&desc,&data,ultraCloudTexture11.GetAddressOf()),"Direct3D 11 cloud shadow texture");
        check(dx11.device->CreateShaderResourceView(ultraCloudTexture11.Get(),nullptr,
            ultraCloudView11.GetAddressOf()),"Direct3D 11 cloud shadow view");
    } else dx11.context->UpdateSubresource(ultraCloudTexture11.Get(),0,nullptr,clouds->rgba.data(),
        CUltraCloudShadowState::Resolution*4,0);
    ultraCloudGeneration=clouds->generation;
}

void beginAeroActorRayFrame() {
    actorRayShadow11.active=false;
    actorRayShadow11.actorCount=0;
}
unsigned aeroActorRayCount() { return actorRayShadow11.actorCount; }
bool setAeroActorRayScene(const revcs_ray_shadows::Scene* scene) {
    auto& state=actorRayShadow11;
    state.active=false;
    constexpr size_t triangleCap=revcs_ray_shadows::actorTriangleLimit;
    constexpr size_t nodeCap=triangleCap*2u;
    if(!scene||!dx11.device||!dx11.context||scene->nodes.empty()||scene->triangles.empty()||
        scene->nodes.size()>nodeCap||scene->triangles.size()>triangleCap)return false;
    const auto initialize=[&](UINT bytes,ComPtr<ID3D11Buffer>& buffer,
        ComPtr<ID3D11ShaderResourceView>& view) {
        if(buffer&&view)return true;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=bytes;
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride=16;
        if(FAILED(dx11.device->CreateBuffer(&desc,nullptr,buffer.ReleaseAndGetAddressOf())))return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format=DXGI_FORMAT_UNKNOWN;
        srv.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
        srv.Buffer.NumElements=bytes/16;
        return SUCCEEDED(dx11.device->CreateShaderResourceView(buffer.Get(),&srv,view.ReleaseAndGetAddressOf()));
    };
    if(!initialize(UINT(nodeCap*sizeof(revcs_ray_shadows::Node)),state.nodes,state.nodeView)||
        !initialize(UINT(triangleCap*sizeof(revcs_ray_shadows::Triangle)),state.triangles,state.triangleView))
        return false;
    if(!state.constants) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=UINT(sizeof(Dx11RayShadowConstants));
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(FAILED(dx11.device->CreateBuffer(&desc,nullptr,state.constants.GetAddressOf())))return false;
    }
    ID3D11ShaderResourceView* emptyViews[2]{};
    ID3D11Buffer* emptyConstants=nullptr;
    dx11.context->PSSetShaderResources(19,2,emptyViews);
    dx11.context->PSSetConstantBuffers(8,1,&emptyConstants);
    // A structured buffer cannot be created with CPU-access flags. Upload
    // just the populated prefix to DEFAULT buffers; commands are ordered
    // after the preceding actor's draws on this immediate context.
    const auto copy=[&](ID3D11Buffer* buffer,const void* from,size_t bytes) {
        D3D11_BOX box{};
        box.right=UINT(bytes);
        box.bottom=box.back=1;
        dx11.context->UpdateSubresource(buffer,0,&box,from,0,0);
    };
    const Dx11RayShadowConstants params{UINT(scene->nodes.size()),4.f,{0,0}};
    copy(state.nodes.Get(),scene->nodes.data(),scene->nodes.size()*sizeof(scene->nodes.front()));
    copy(state.triangles.Get(),scene->triangles.data(),scene->triangles.size()*sizeof(scene->triangles.front()));
    dx11.context->UpdateSubresource(state.constants.Get(),0,nullptr,&params,0,0);
    state.active=true;
    if(state.active)++state.actorCount;
    return state.active;
}
void activateAeroRayShadows(bool active) {
    rayShadowFrame11=active&&rayShadowNodes11&&rayShadowTriangles11&&rayShadowConstants11;
}
bool aeroRayShadowsActive() { return rayShadowFrame11; }
bool setAeroRayShadowScene(const revcs_ray_shadows::Scene* scene) {
    activateAeroRayShadows(false);
    rayShadowNodes11.Reset();
    rayShadowTriangles11.Reset();
    rayShadowConstants11.Reset();
    if(!scene||!dx11.device||scene->nodes.empty()||scene->triangles.empty()||
        scene->nodes.size()>32000u||scene->triangles.size()>16000u)return false;
    const auto upload=[&](const void* values,UINT bytes,ID3D11ShaderResourceView** view) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=bytes;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride=16;
        D3D11_SUBRESOURCE_DATA initial{};
        initial.pSysMem=values;
        ComPtr<ID3D11Buffer> buffer;
        if(FAILED(dx11.device->CreateBuffer(&desc,&initial,buffer.GetAddressOf())))return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format=DXGI_FORMAT_UNKNOWN;
        srv.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
        srv.Buffer.NumElements=bytes/16;
        return SUCCEEDED(dx11.device->CreateShaderResourceView(buffer.Get(),&srv,view));
    };
    ComPtr<ID3D11ShaderResourceView> nodes,triangles;
    ComPtr<ID3D11Buffer> constantsBuffer;
    if(!upload(scene->nodes.data(),UINT(scene->nodes.size()*sizeof(scene->nodes.front())),nodes.GetAddressOf())||
       !upload(scene->triangles.data(),UINT(scene->triangles.size()*sizeof(scene->triangles.front())),triangles.GetAddressOf()))
        return false;
    const Dx11RayShadowConstants constantsData{UINT(scene->nodes.size()),6.0f,{0.f,0.f}};
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=UINT(sizeof(constantsData));
    desc.Usage=D3D11_USAGE_IMMUTABLE;
    desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem=&constantsData;
    if(FAILED(dx11.device->CreateBuffer(&desc,&initial,constantsBuffer.GetAddressOf())))return false;
    rayShadowNodes11=std::move(nodes);
    rayShadowTriangles11=std::move(triangles);
    rayShadowConstants11=std::move(constantsBuffer);
    return true;
}
void setAeroUltraDiffuseVolume(const CUltraProbeVolume* volume) {
    if(!volume||!volume->initialized) {
        ultraDiffuseTexture11.Reset();ultraDiffuseView11.Reset();ultraDiffuseConstants11.Reset();
        ultraDiffuseState11={};ultraDiffuseGeneration11=0;
        release(ultraDiffuseTexture9);ultraDiffuseGeneration9=0;ultraFrame9={};return;
    }
    ultraDiffuseState11={volume->shaderOrigin(),volume->shaderParameters()};
    if(device&&!dx11.device) {
        if(ultraDiffuseGeneration9==volume->generation&&ultraDiffuseTexture9)return;
        if(!ultraDiffuseTexture9) {
            const HRESULT created=device->CreateTexture(CUltraProbeVolume::TextureWidth,
                CUltraProbeVolume::TextureHeight,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_MANAGED,&ultraDiffuseTexture9,nullptr);
            if(FAILED(created)){ultraDiffuseState11[1][3]=0;return;}
        }
        D3DLOCKED_RECT locked{};
        if(FAILED(ultraDiffuseTexture9->LockRect(0,&locked,nullptr,0))){ultraDiffuseState11[1][3]=0;return;}
        for(unsigned row=0;row<CUltraProbeVolume::TextureHeight;++row)
            std::memcpy(static_cast<uint8_t*>(locked.pBits)+size_t(row)*size_t(locked.Pitch),
                volume->texels.data()+row*CUltraProbeVolume::TextureWidth*4,
                CUltraProbeVolume::TextureWidth*16);
        ultraDiffuseTexture9->UnlockRect(0);ultraDiffuseGeneration9=volume->generation;return;
    }
    if(!dx11.device||!dx11.context)return;
    if(!ultraDiffuseConstants11) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(ultraDiffuseState11);
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(dx11.device->CreateBuffer(&desc,nullptr,ultraDiffuseConstants11.GetAddressOf()),"Direct3D 11 probe constants");
    }
    ultraDiffuseState11={volume->shaderOrigin(),volume->shaderParameters()};
    if(ultraDiffuseGeneration11==volume->generation&&ultraDiffuseTexture11)return;
    if(!ultraDiffuseTexture11) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=CUltraProbeVolume::TextureWidth;
        desc.Height=CUltraProbeVolume::TextureHeight;desc.MipLevels=1;desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;desc.SampleDesc.Count=1;
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA data{volume->texels.data(),desc.Width*16,0};
        check(dx11.device->CreateTexture2D(&desc,&data,ultraDiffuseTexture11.GetAddressOf()),"Direct3D 11 probe texture");
        check(dx11.device->CreateShaderResourceView(ultraDiffuseTexture11.Get(),nullptr,
            ultraDiffuseView11.GetAddressOf()),"Direct3D 11 probe view");
    } else dx11.context->UpdateSubresource(ultraDiffuseTexture11.Get(),0,nullptr,volume->texels.data(),
        CUltraProbeVolume::TextureWidth*16,0);
    ultraDiffuseGeneration11=volume->generation;
}

void setAeroUltraMaterial(int material,float hullWaterHeight,float hullSun) {
    ultraMaterial11[1]=float(std::clamp(material,0,11));
    hullLight11={hullWaterHeight,hullSun};
    if(surface==&aeroUltraHighShader)constants[134]=ultraMaterial11[1];
}
void setAeroUltraFrame(bool enabled,const float* eyeToWorld,const std::array<float,4>& weather,
    const CVehicleEnvironmentState* probe) {
    ultraMaterial11={enabled?1.f:0.f,0,0,0};
    ultraWeather11=weather;
    ultraEyeToWorld11=identity();
    ultraProbeTexture11=0;ultraProbeIrradiance11={};
    if(eyeToWorld)std::copy_n(eyeToWorld,16,ultraEyeToWorld11.begin());
    if(surface==&aeroUltraHighShader){constants[134]=0;constants[135]=enabled?weather[0]:0.f;}
    ultraFrame9={};
    for(unsigned column=0;column<4;++column)for(unsigned row=0;row<4;++row)
        ultraFrame9[column][row]=ultraEyeToWorld11[column*4+row];
    ultraFrame9[12]=weather;
    // # A complete reflection atlas is usable while the diffuse lighting
    // # coefficients are still being refreshed during movement.
    if(!enabled||!probe||!probe->ready||!probe->texture||(!dx11.device&&probe->irradianceFaces!=63))return;
    ultraMaterial11[3]=1;
    ultraProbeTexture11=probe->texture;
    for(unsigned axis=0;axis<3;++axis){
        ultraProbeOrigin11[axis]=probe->position[axis];
        ultraProbeMin11[axis]=probe->probeMinimum[axis];ultraProbeMax11[axis]=probe->probeMaximum[axis];
        if(probe->irradianceFaces==63)for(unsigned coefficient=0;coefficient<4;++coefficient)
            ultraProbeIrradiance11[coefficient][axis]=probe->diffuseIrradiance[coefficient][axis];
    }
    ultraFrame9[4]=ultraProbeOrigin11;ultraFrame9[5]=ultraProbeMin11;ultraFrame9[6]=ultraProbeMax11;
    for(unsigned coefficient=0;coefficient<4;++coefficient)ultraFrame9[7+coefficient]=ultraProbeIrradiance11[coefficient];
    ultraFrame9[11][0]=1;
}

void setAeroCharacterMaterial(int material) {
    if(surface==&aeroUltraHighShader)constants[133]=float(std::clamp(material,0,5));
}
void setPrelightScale(float scale) {
    constants[49]=std::isfinite(scale)&&scale>=0.0f?scale:1.0f;
}
void setPspStripState(int lodMode,float lodSlope,float depthOffset) {
    if(!surface||!surface->psp)return;
    constants[96]=float(lodMode);
    constants[97]=std::isfinite(lodSlope)?lodSlope:1.0f;
    constants[98]=std::isfinite(depthOffset)?depthOffset:0.0f;
}
void setPspPrelitModel(bool prelit) {
    if(surface&&surface->psp)constants[87]=prelit?1.0f:0.0f;
}
void setPspChristmasGround(bool enabled) {
    if(surface&&surface->psp)constants[119]=enabled?1.0f:0.0f;
}
void setChristmasSnowNeutralAmount(float amount) {
    if(surface&&!surface->psp)
        constants[138]=std::isfinite(amount)?std::clamp(amount,0.0f,1.0f):0.0f;
}
void setPspLocalLight(unsigned index,const float* eyeDirection,const float* color) {
    if(!surface||!surface->psp||index>=2)return;
    const size_t offset=100+size_t(index)*8;
    for(size_t axis=0;axis<3;++axis) {
        constants[offset+axis]=eyeDirection&&std::isfinite(eyeDirection[axis])?eyeDirection[axis]:0.0f;
        constants[offset+4+axis]=color&&std::isfinite(color[axis])?std::clamp(color[axis],0.0f,1.0f):0.0f;
    }
}
void setPs2Lighting(const CPs2LightingColors& colors,const CPs2FogParameters& fog) {
    if(!surface||!surface->ps2)return;
    std::copy(colors.world.multiplier.begin(),colors.world.multiplier.end(),constants.begin()+76);
    std::copy(colors.world.additive.begin(),colors.world.additive.end(),constants.begin()+80);
    std::copy(colors.world.ceiling.begin(),colors.world.ceiling.end(),constants.begin()+84);
    std::copy(colors.actorAmbient.begin(),colors.actorAmbient.end(),constants.begin()+88);
    std::copy(colors.actorDirectional.begin(),colors.actorDirectional.end(),constants.begin()+92);
    const auto selectedFog=underwaterFrame.enabled&&underwaterFrame.immersion>0&&!environmentCaptureActive?
        Ps2FogParameters(constants[44],constants[45]):fog;
    constants[96]=selectedFog.slope;
    constants[97]=selectedFog.intercept;
    constants[98]=selectedFog.enabled?1.0f:0.0f;
}
void setPs2PrelitModel(bool prelit) {
    if(surface&&surface->ps2)constants[135]=prelit?1.0f:0.0f;
}
void setPs2LocalLight(unsigned index,const float* eyeDirection,const float* color) {
    if(!surface||!surface->ps2||index>=3)return;
    const size_t offset=108+size_t(index)*8;
    for(size_t axis=0;axis<3;++axis) {
        constants[offset+axis]=eyeDirection&&std::isfinite(eyeDirection[axis])?eyeDirection[axis]:0.0f;
        constants[offset+4+axis]=color&&std::isfinite(color[axis])?std::clamp(color[axis],0.0f,255.0f):0.0f;
    }
}
void setPs2EnvironmentCoefficient(float coefficient) {
    if(surface&&surface->ps2)
        constants[136]=std::isfinite(coefficient)?std::clamp(coefficient,0.0f,255.0f):0.0f;
}
void setPs2BudokaiReflection(bool enabled) {
    if(surface&&surface->ps2)constants[137]=enabled?1.0f:0.0f;
}
void setPs2EnvironmentBasis(const float* s,const float* t) {
    if(!surface||!surface->ps2)return;
    for(size_t axis=0;axis<3;++axis) {
        constants[100+axis]=s&&std::isfinite(s[axis])?s[axis]:0.0f;
        constants[104+axis]=t&&std::isfinite(t[axis])?t[axis]:0.0f;
    }
}
void glBegin(GLenum mode){primitive=mode;vertices.clear();}
void glEnd(){submit(primitive,vertices);vertices.clear();}
void glVertex3f(GLfloat x,GLfloat y,GLfloat z){Vertex v=state.vertex;v.x=x;v.y=y;v.z=z;vertices.push_back(v);}
void glVertex2f(GLfloat x,GLfloat y){glVertex3f(x,y,0);}
void glVertex3fv(const GLfloat* p){glVertex3f(p[0],p[1],p[2]);}
void glColor4f(GLfloat r,GLfloat g,GLfloat b,GLfloat a){state.vertex.color=color(r,g,b,a);}
void glColor4fv(const GLfloat* p){glColor4f(p[0],p[1],p[2],p[3]);}
void glColor3f(GLfloat r,GLfloat g,GLfloat b){glColor4f(r,g,b,1);}
void glColor3fv(const GLfloat* p){glColor3f(p[0],p[1],p[2]);}
void glColor4ub(GLubyte r,GLubyte g,GLubyte b,GLubyte a){state.vertex.color=D3DCOLOR_ARGB(a,r,g,b);}
void glColor3ub(GLubyte r,GLubyte g,GLubyte b){glColor4ub(r,g,b,255);}
void glNormal3f(GLfloat x,GLfloat y,GLfloat z){state.vertex.nx=x;state.vertex.ny=y;state.vertex.nz=z;}
void glTexCoord2f(GLfloat u,GLfloat v){state.textureCoordinate={u,v,0,1};state.vertex.u=u;state.vertex.v=v;}
void glTexCoord4fv(const GLfloat* p){std::copy_n(p,4,state.textureCoordinate.begin());state.vertex.u=p[0];state.vertex.v=p[1];state.vertex.u1=p[2];state.vertex.v1=p[3];}
void glEnable(GLenum cap){state.enabled.insert(cap);}
void glDisable(GLenum cap){state.enabled.erase(cap);}
GLboolean glIsEnabled(GLenum cap){return enabled(cap)?GL_TRUE:GL_FALSE;}
void glGetBooleanv(GLenum key,GLboolean* values) {
    if(!values)return;
    if(key==GL_DEPTH_WRITEMASK){*values=state.depthWrite?GL_TRUE:GL_FALSE;return;}
    if(key==GL_COLOR_WRITEMASK){
        for(unsigned i=0;i<4;++i)values[i]=state.colorWrite[i]?GL_TRUE:GL_FALSE;
        return;
    }
    *values=enabled(key)?GL_TRUE:GL_FALSE;
}
void glEnableClientState(GLenum cap){client.enabled.insert(cap);}
void glDisableClientState(GLenum cap){client.enabled.erase(cap);}
void glClearColor(GLfloat r,GLfloat g,GLfloat b,GLfloat a){state.clear={r,g,b,a};}
void glClearStencil(GLint value){state.stencilClear=value;}
void glColorMask(GLboolean r,GLboolean g,GLboolean b,GLboolean a){
    state.colorWrite={r!=GL_FALSE,g!=GL_FALSE,b!=GL_FALSE,a!=GL_FALSE};
}
void glStencilFunc(GLenum func,GLint reference,GLuint mask){
    if(func<GL_NEVER||func>GL_ALWAYS){lastError=GL_INVALID_ENUM;return;}
    state.stencilFunc=func;state.stencilReference=reference;state.stencilReadMask=mask;
}
void glStencilMask(GLuint mask){state.stencilWriteMask=mask;}
void glStencilOp(GLenum fail,GLenum depthFail,GLenum depthPass){
    if(!validStencilOperation(fail)||!validStencilOperation(depthFail)||!validStencilOperation(depthPass)){
        lastError=GL_INVALID_ENUM;return;
    }
    state.stencilFail=fail;state.stencilDepthFail=depthFail;state.stencilDepthPass=depthPass;
}
void glClear(GLbitfield mask) {
    if(!ready())return;
    if(dx11.device){clear11(mask);return;}
    applyState();
    DWORD flags=0;
    if(mask&GL_COLOR_BUFFER_BIT)flags|=D3DCLEAR_TARGET;
    if(mask&GL_DEPTH_BUFFER_BIT)flags|=D3DCLEAR_ZBUFFER;
    if((mask&GL_STENCIL_BUFFER_BIT)&&currentDepthHasStencil()) {
        const GLuint writeMask=state.stencilWriteMask&0xffu;
        if(writeMask==0xffu) flags|=D3DCLEAR_STENCIL;
        else if(writeMask!=0) lastError=GL_INVALID_OPERATION;
    }
    if(!flags)return;
    D3DRECT rect{};
    DWORD count=0;
    if(enabled(GL_SCISSOR_TEST)) {
        const int width=renderTargetWidth?renderTargetWidth:int(presentParameters.BackBufferWidth);
        const int height=renderTargetHeight?renderTargetHeight:int(presentParameters.BackBufferHeight);
        rect.x1=std::clamp(state.scissor[0],0,width);
        rect.y1=std::clamp(height-state.scissor[1]-state.scissor[3],0,height);
        rect.x2=std::clamp(state.scissor[0]+state.scissor[2],0,width);
        rect.y2=std::clamp(height-state.scissor[1],0,height);
        if(rect.x2<=rect.x1||rect.y2<=rect.y1)return;
        count=1;
    }
    check(device->Clear(count,count?&rect:nullptr,flags,
        color(state.clear[0],state.clear[1],state.clear[2],state.clear[3]),1,DWORD(state.stencilClear)&0xffu),
        "Direct3D clear");
}
void glViewport(GLint x,GLint y,GLsizei w,GLsizei h){state.viewport={x,y,w,h};}
void glScissor(GLint x,GLint y,GLsizei w,GLsizei h){state.scissor={x,y,w,h};}
void glMatrixMode(GLenum mode){state.matrixMode=mode;}
void glLoadIdentity(){matrix()=identity();}
void glLoadMatrixf(const GLfloat* p){std::copy_n(p,16,matrix().begin());}
void glLoadMatrixd(const GLdouble* p){for(int i=0;i<16;++i)matrix()[i]=float(p[i]);}
void glMultMatrixf(const GLfloat* p){Matrix m;std::copy_n(p,16,m.begin());matrix()=multiply(matrix(),m);}
void glPushMatrix(){auto& s=matrices[state.matrixMode==GL_PROJECTION?1:state.matrixMode==GL_TEXTURE?2:0];s.push_back(s.back());}
void glPopMatrix(){auto& s=matrices[state.matrixMode==GL_PROJECTION?1:state.matrixMode==GL_TEXTURE?2:0];if(s.size()>1)s.pop_back();else lastError=GL_STACK_UNDERFLOW;}
void glTranslatef(GLfloat x,GLfloat y,GLfloat z){Matrix m=identity();m[12]=x;m[13]=y;m[14]=z;glMultMatrixf(m.data());}
void glScalef(GLfloat x,GLfloat y,GLfloat z){Matrix m=identity();m[0]=x;m[5]=y;m[10]=z;glMultMatrixf(m.data());}
void glRotatef(GLfloat a,GLfloat x,GLfloat y,GLfloat z){float len=std::sqrt(x*x+y*y+z*z);if(len==0)return;x/=len;y/=len;z/=len;float c=std::cos(a*.0174532925199433f),s=std::sin(a*.0174532925199433f),t=1-c;Matrix m={t*x*x+c,t*x*y+s*z,t*x*z-s*y,0,t*x*y-s*z,t*y*y+c,t*y*z+s*x,0,t*x*z+s*y,t*y*z-s*x,t*z*z+c,0,0,0,0,1};glMultMatrixf(m.data());}
void glOrtho(GLdouble l,GLdouble r,GLdouble b,GLdouble t,GLdouble n,GLdouble f){Matrix m=identity();m[0]=float(2/(r-l));m[5]=float(2/(t-b));m[10]=float(-2/(f-n));m[12]=float(-(r+l)/(r-l));m[13]=float(-(t+b)/(t-b));m[14]=float(-(f+n)/(f-n));glMultMatrixf(m.data());}
void glPushAttrib(GLbitfield mask){attributes.push_back({mask,state});}
void glPopAttrib(){
    if(attributes.empty())return;
    const SavedAttributes saved=attributes.back();
    attributes.pop_back();
    if(!dx11.device){state=saved.value;return;}
    const auto& previous=saved.value;
    const GLbitfield mask=saved.mask;
    if((mask&GL_ALL_ATTRIB_BITS)==GL_ALL_ATTRIB_BITS){state=previous;return;}
    const auto restoreEnable=[&](GLenum flag){
        if(previous.enabled.count(flag))state.enabled.insert(flag);
        else state.enabled.erase(flag);
    };
    if(mask&GL_ENABLE_BIT)state.enabled=previous.enabled;
    if(mask&GL_CURRENT_BIT){state.vertex=previous.vertex;state.textureCoordinate=previous.textureCoordinate;
        state.rasterX=previous.rasterX;state.rasterY=previous.rasterY;state.rasterZ=previous.rasterZ;}
    if(mask&GL_TRANSFORM_BIT){state.matrixMode=previous.matrixMode;restoreEnable(GL_NORMALIZE);}
    if(mask&GL_VIEWPORT_BIT)state.viewport=previous.viewport;
    if(mask&GL_SCISSOR_BIT){state.scissor=previous.scissor;restoreEnable(GL_SCISSOR_TEST);}
    if(mask&GL_COLOR_BUFFER_BIT){state.src=previous.src;state.dst=previous.dst;
        state.worldCutout=previous.worldCutout;
        state.alphaFunc=previous.alphaFunc;state.alphaRef=previous.alphaRef;state.clear=previous.clear;
        state.colorWrite=previous.colorWrite;restoreEnable(GL_BLEND);restoreEnable(GL_ALPHA_TEST);}
    if(mask&GL_DEPTH_BUFFER_BIT){state.depthFunc=previous.depthFunc;state.depthWrite=previous.depthWrite;
        restoreEnable(GL_DEPTH_TEST);}
    if(mask&GL_STENCIL_BUFFER_BIT){state.stencilFunc=previous.stencilFunc;state.stencilFail=previous.stencilFail;
        state.stencilDepthFail=previous.stencilDepthFail;state.stencilDepthPass=previous.stencilDepthPass;
        state.stencilReadMask=previous.stencilReadMask;state.stencilWriteMask=previous.stencilWriteMask;
        state.stencilReference=previous.stencilReference;state.stencilClear=previous.stencilClear;
        restoreEnable(GL_STENCIL_TEST);}
    if(mask&GL_TEXTURE_BIT){state.texture=previous.texture;state.texEnv=previous.texEnv;restoreEnable(GL_TEXTURE_2D);}
    if(mask&GL_POLYGON_BIT){state.polygon=previous.polygon;state.cull=previous.cull;state.frontFace=previous.frontFace;
        state.offset=previous.offset;state.offsetFactor=previous.offsetFactor;restoreEnable(GL_CULL_FACE);
        restoreEnable(GL_POLYGON_OFFSET_FILL);restoreEnable(GL_POLYGON_SMOOTH);}
    if(mask&GL_LIGHTING_BIT){state.shade=previous.shade;state.ambient=previous.ambient;
        state.lightDiffuse=previous.lightDiffuse;state.lightPosition=previous.lightPosition;
        restoreEnable(GL_LIGHTING);restoreEnable(GL_COLOR_MATERIAL);
        for(GLenum light=GL_LIGHT0;light<=GL_LIGHT7;++light)restoreEnable(light);}
    if(mask&GL_FOG_BIT){state.fogMode=previous.fogMode;state.fogStart=previous.fogStart;
        state.fogEnd=previous.fogEnd;state.fog=previous.fog;restoreEnable(GL_FOG);}
    if(mask&GL_POINT_BIT){state.point=previous.point;restoreEnable(GL_POINT_SMOOTH);}
    if(mask&GL_LINE_BIT){state.line=previous.line;restoreEnable(GL_LINE_SMOOTH);}
    if(mask&GL_LIST_BIT)state.listBase=previous.listBase;
}
void glPushClientAttrib(GLbitfield){clients.push_back(client);}
void glPopClientAttrib(){if(!clients.empty()){client=clients.back();clients.pop_back();}}
void glGetIntegerv(GLenum key,GLint* p){
    if(key==GL_MAX_TEXTURE_SIZE){
        *p=dx11.device?D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION:
            GLint(std::min(deviceCapabilities.MaxTextureWidth,deviceCapabilities.MaxTextureHeight));
        return;
    }
    switch(key){case GL_VIEWPORT:std::copy(state.viewport.begin(),state.viewport.end(),p);break;case GL_SCISSOR_BOX:std::copy(state.scissor.begin(),state.scissor.end(),p);break;case GL_POLYGON_MODE:p[0]=p[1]=state.polygon;break;case GL_FRONT_FACE:*p=state.frontFace;break;case GL_CULL_FACE_MODE:*p=state.cull;break;case GL_MATRIX_MODE:*p=state.matrixMode;break;case GL_TEXTURE_BINDING_2D:*p=state.texture;break;case GL_SHADE_MODEL:*p=state.shade;break;case GL_UNPACK_ALIGNMENT:*p=client.alignment;break;case GL_UNPACK_ROW_LENGTH:*p=client.rowLength;break;case GL_DEPTH_BITS:*p=currentDepthBits();break;case GL_STENCIL_BITS:*p=currentDepthHasStencil()?8:0;break;default:*p=0;lastError=GL_INVALID_ENUM;}}
static size_t copyFloatState(GLenum key,GLfloat* p){
    if(key==GL_CURRENT_TEXTURE_COORDS){
        std::copy(state.textureCoordinate.begin(),state.textureCoordinate.end(),p);return 4;
    }
    if(key==GL_MODELVIEW_MATRIX||key==GL_PROJECTION_MATRIX||key==GL_TEXTURE_MATRIX){
        const auto& m=matrices[key==GL_PROJECTION_MATRIX?1:key==GL_TEXTURE_MATRIX?2:0].back();
        std::copy(m.begin(),m.end(),p);return m.size();
    }
    // Unknown queries must not write a matrix into a possibly scalar destination.
    lastError=GL_INVALID_ENUM;return 0;
}
void glGetFloatv(GLenum key,GLfloat* p){copyFloatState(key,p);}
void glGetDoublev(GLenum key,GLdouble* p){float values[16];const size_t count=copyFloatState(key,values);std::copy_n(values,count,p);}
void glGetTexEnviv(GLenum,GLenum,GLint* p){*p=state.texEnv;}
void glGetTexLevelParameteriv(GLenum,GLint level,GLenum key,GLint* value) {
    *value=0;
    if(level<0) {lastError=GL_INVALID_VALUE;return;}
    if(key!=GL_TEXTURE_WIDTH&&key!=GL_TEXTURE_HEIGHT) {lastError=GL_INVALID_ENUM;return;}
    const auto found=textures.find(state.texture);
    if(found==textures.end())return;
    if(dx11.device) {
        const auto& t=found->second.native11;
        if(UINT(level)<t.levels)*value=GLint(std::max(1u,(key==GL_TEXTURE_WIDTH?t.width:t.height)>>level));
        return;
    }
    if(!found->second.object)return;
    auto* texture=found->second.object;
    D3DSURFACE_DESC description{};
    if(UINT(level)>=texture->GetLevelCount()||FAILED(texture->GetLevelDesc(UINT(level),&description)))return;
    *value=GLint(key==GL_TEXTURE_WIDTH?description.Width:description.Height);
}
void glGetTexParameteriv(GLenum,GLenum key,GLint* value) {
    *value=0;
    const auto found=textures.find(state.texture);
    if(found==textures.end())return;
    const auto& texture=found->second;
    if(key==GL_TEXTURE_MIN_FILTER)*value=texture.minFilter;
    else if(key==GL_TEXTURE_MAG_FILTER)*value=texture.magFilter;
    else if(key==GL_TEXTURE_WRAP_S)*value=texture.wrapS;
    else if(key==GL_TEXTURE_WRAP_T)*value=texture.wrapT;
    else if(key==TextureMaxLevel)*value=texture.maximumLevel;
    else lastError=GL_INVALID_ENUM;
}
GLenum glGetError(){GLenum r=lastError;lastError=GL_NO_ERROR;return r;}
GLboolean glIsTexture(GLuint texture) {
    const auto it=textures.find(texture);
    return texture&&it!=textures.end()&&(it->second.bound||it->second.object||it->second.native11.resource)?GL_TRUE:GL_FALSE;
}
void glGenTextures(GLsizei n,GLuint* p){for(int i=0;i<n;++i){p[i]=nextTexture++;textures.emplace(p[i],Texture{});}}
void glDeleteTextures(GLsizei n,const GLuint* p){for(int i=0;i<n;++i){auto it=textures.find(p[i]);if(it!=textures.end()){release(it->second.object);textures.erase(it);}if(state.texture==p[i])state.texture=0;}}
void glBindTexture(GLenum,GLuint id){state.texture=id;if(id)textures[id].bound=true;}
void glTexParameteri(GLenum,GLenum key,GLint value) {
    auto& texture=textures[state.texture];
    if(key==GL_TEXTURE_MIN_FILTER)texture.minFilter=value;
    else if(key==GL_TEXTURE_MAG_FILTER)texture.magFilter=value;
    else if(key==GL_TEXTURE_WRAP_S)texture.wrapS=value;
    else if(key==GL_TEXTURE_WRAP_T)texture.wrapT=value;
    else if(key==TextureMaxLevel) {
        if(value<0)lastError=GL_INVALID_VALUE;
        else texture.maximumLevel=value;
    }
}
void glTexEnvi(GLenum,GLenum,GLint value){state.texEnv=value;}
void glPixelStorei(GLenum key,GLint value){if(key==GL_UNPACK_ALIGNMENT)client.alignment=value;else if(key==GL_UNPACK_ROW_LENGTH)client.rowLength=value;}
void glTexImage2D(GLenum,GLint level,GLint,GLsizei w,GLsizei h,GLint,GLenum format,GLenum type,const GLvoid* pixels){
    if(level<0||w<=0||h<=0||type!=GL_UNSIGNED_BYTE||
        (format!=GL_RGBA&&format!=GL_RGB&&format!=GL_BGRA_EXT)) {
        lastError=GL_INVALID_VALUE;
        return;
    }
    auto& texture=textures[state.texture];
    if(dx11.device) {
        if(w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION){lastError=GL_INVALID_VALUE;return;}
        auto& t=texture.native11;
        if(level==0) {
            int levels=1;
            for(int span=std::max(w,h);span>1;span/=2)++levels;
            const UINT count=UINT(std::min(levels-1,texture.maximumLevel)+1);
            // # The movies already come in BGRA. Keep them that way if the card allows it.
            if(format!=GL_BGRA_EXT||FAILED(dx11.texture(t,UINT(w),UINT(h),count,
                D3D11_BIND_SHADER_RESOURCE,DXGI_FORMAT_B8G8R8A8_UNORM)))
                check(dx11.texture(t,UINT(w),UINT(h),count),"Direct3D 11 texture allocation");
        }
        if(UINT(level)>=t.levels||UINT(w)!=std::max(1u,t.width>>level)||UINT(h)!=std::max(1u,t.height>>level)){
            lastError=GL_INVALID_VALUE;return;
        }
        uploadTexture11(t,level,0,0,w,h,format,pixels);return;
    }
    IDirect3DTexture9* fresh=nullptr;
    IDirect3DTexture9* target=texture.object;
    if(level==0) {
        int completeLevels=1;
        for(int span=std::max(w,h);span>1;span/=2)++completeLevels;
        const UINT levels=UINT(1+std::min(texture.maximumLevel,completeLevels-1));
        check(device->CreateTexture(w,h,levels,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&fresh,nullptr),
            "Direct3D texture allocation");
        target=fresh;
    } else {
        D3DSURFACE_DESC description{};
        if(!target||UINT(level)>=target->GetLevelCount()||
            FAILED(target->GetLevelDesc(UINT(level),&description))||
            description.Width!=UINT(w)||description.Height!=UINT(h)) {
            lastError=GL_INVALID_VALUE;
            return;
        }
    }
    D3DLOCKED_RECT lock{};
    HRESULT hr=target->LockRect(UINT(level),&lock,nullptr,0);
    if(FAILED(hr)){release(fresh);check(hr,"Direct3D texture lock");}
    copyTextureRows(static_cast<uint8_t*>(lock.pBits),lock.Pitch,GL_BGRA_EXT,pixels,format,w,h);
    target->UnlockRect(UINT(level));
    if(fresh) {
        release(texture.object);
        texture.object=fresh;
    }
}
void glTexSubImage2D(GLenum,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,
    GLenum format,GLenum type,const GLvoid* pixels) {
    if(level<0||x<0||y<0||w<0||h<0||type!=GL_UNSIGNED_BYTE||
        (format!=GL_RGBA&&format!=GL_RGB&&format!=GL_BGRA_EXT)) {
        lastError=GL_INVALID_VALUE;
        return;
    }
    if(!w||!h)return;
    const auto found=textures.find(state.texture);
    if(dx11.device){
        if(!pixels||found==textures.end()){lastError=GL_INVALID_VALUE;return;}
        auto& t=found->second.native11;
        if(UINT(level)>=t.levels||uint64_t(x)+unsigned(w)>std::max(1u,t.width>>level)||
                uint64_t(y)+unsigned(h)>std::max(1u,t.height>>level)){lastError=GL_INVALID_VALUE;return;}
        uploadTexture11(t,level,x,y,w,h,format,pixels);return;
    }
    D3DSURFACE_DESC description{};
    if(!pixels||found==textures.end()||!found->second.object||
        UINT(level)>=found->second.object->GetLevelCount()||
        FAILED(found->second.object->GetLevelDesc(UINT(level),&description))||
        uint64_t(x)+unsigned(w)>description.Width||uint64_t(y)+unsigned(h)>description.Height) {
        lastError=GL_INVALID_VALUE;
        return;
    }
    auto* texture=found->second.object;
    D3DLOCKED_RECT lock{};
    check(texture->LockRect(UINT(level),&lock,nullptr,0),"Direct3D texture update lock");
    auto* destination=static_cast<uint8_t*>(lock.pBits)+std::ptrdiff_t(y)*lock.Pitch+size_t(x)*4;
    copyTextureRows(destination,lock.Pitch,GL_BGRA_EXT,pixels,format,w,h);
    texture->UnlockRect(UINT(level));
}
void glVertexPointer(GLint size,GLenum type,GLsizei stride,const GLvoid* p){client.position={size,type,stride,static_cast<const unsigned char*>(p)};}
void glColorPointer(GLint size,GLenum type,GLsizei stride,const GLvoid* p){client.color={size,type,stride,static_cast<const unsigned char*>(p)};}
void glNormalPointer(GLenum type,GLsizei stride,const GLvoid* p) {
    if(stride<0) {
        lastError=GL_INVALID_VALUE;
        return;
    }
    if(type!=GL_BYTE&&type!=GL_SHORT&&type!=GL_INT&&type!=GL_FLOAT&&type!=GL_DOUBLE) {
        lastError=GL_INVALID_ENUM;
        return;
    }
    client.normal={3,type,stride,static_cast<const unsigned char*>(p)};
}
void glTexCoordPointer(GLint size,GLenum type,GLsizei stride,const GLvoid* p){client.uv={size,type,stride,static_cast<const unsigned char*>(p)};}
static float component(const Pointer& p,size_t index,int c,float fallback){if(!p.data||c>=p.size)return fallback;size_t unit=p.type==GL_UNSIGNED_BYTE?1:4;const auto* at=p.data+index*(p.stride?p.stride:p.size*unit)+c*unit;if(p.type==GL_UNSIGNED_BYTE)return *at/255.f;float f;std::memcpy(&f,at,4);return f;}
template<class T>
float normalComponentValue(const Pointer& pointer,size_t index,int channel,double divisor) {
    const size_t stride=pointer.stride?size_t(pointer.stride):3u*sizeof(T);
    const auto* address=pointer.data+index*stride+size_t(channel)*sizeof(T);
    T value;
    std::memcpy(&value,address,sizeof(value));
    const double normalized=double(value)/divisor;
    return float(divisor==1.0?normalized:std::max(-1.0,normalized));
}
static float normalComponent(const Pointer& pointer,size_t index,int channel,float fallback) {
    if(!pointer.data)return fallback;
    switch(pointer.type) {
    case GL_BYTE:return normalComponentValue<int8_t>(pointer,index,channel,127.0);
    case GL_SHORT:return normalComponentValue<int16_t>(pointer,index,channel,32767.0);
    case GL_INT:return normalComponentValue<int32_t>(pointer,index,channel,2147483647.0);
    case GL_FLOAT:return normalComponentValue<float>(pointer,index,channel,1.0);
    case GL_DOUBLE:return normalComponentValue<double>(pointer,index,channel,1.0);
    default:return fallback;
    }
}
struct ArrayVertexReader {
    Vertex initial=state.vertex;
    bool useColor=client.enabled.count(GL_COLOR_ARRAY)!=0;
    bool useNormal=client.enabled.count(GL_NORMAL_ARRAY)!=0;
    bool useUv=client.enabled.count(GL_TEXTURE_COORD_ARRAY)!=0;
    Vertex read(size_t index) const {
        Vertex vertex=initial;
        vertex.x=component(client.position,index,0,0);
        vertex.y=component(client.position,index,1,0);
        vertex.z=component(client.position,index,2,0);
        if(useColor) {
            vertex.color=color(component(client.color,index,0,1),component(client.color,index,1,1),
                component(client.color,index,2,1),component(client.color,index,3,1));
        }
        if(useNormal) {
            vertex.nx=normalComponent(client.normal,index,0,vertex.nx);
            vertex.ny=normalComponent(client.normal,index,1,vertex.ny);
            vertex.nz=normalComponent(client.normal,index,2,vertex.nz);
        }
        if(useUv) {
            vertex.u=component(client.uv,index,0,0);
            vertex.v=component(client.uv,index,1,0);
            vertex.u1=component(client.uv,index,2,vertex.u);
            vertex.v1=component(client.uv,index,3,vertex.v);
        }
        return vertex;
    }
};
void glDrawArrays(GLenum mode,GLint first,GLsizei count) {
    if(first<0||count<=0||!client.position.data)return;
    const ArrayVertexReader reader;
    vertices.resize(size_t(count));
    for(size_t i=0;i<vertices.size();++i)vertices[i]=reader.read(size_t(first)+i);
    submit(mode,vertices);vertices.clear();
}
void glDrawElements(GLenum mode,GLsizei count,GLenum type,const GLvoid* indices) {
    if(count<=0||!indices||!client.position.data)return;
    if(type!=GL_UNSIGNED_BYTE&&type!=GL_UNSIGNED_SHORT&&type!=GL_UNSIGNED_INT){
        lastError=GL_INVALID_ENUM;return;
    }
    const auto readIndex=[&](size_t i)->uint32_t {
        const auto* data=static_cast<const uint8_t*>(indices);
        if(type==GL_UNSIGNED_INT){uint32_t value;std::memcpy(&value,data+i*4,4);return value;}
        if(type==GL_UNSIGNED_SHORT){uint16_t value;std::memcpy(&value,data+i*2,2);return value;}
        return data[i];
    };
    vertices.clear();
    const ArrayVertexReader reader;
    if(dx11.device&&(mode==GL_TRIANGLES||mode==0x000E)&&count>=12) {
        const size_t used=size_t(count)/3*3;
        uint32_t minimum=UINT32_MAX,maximum=0;
        for(size_t i=0;i<used;++i){
            const uint32_t index=readIndex(i);
            minimum=std::min(minimum,index);maximum=std::max(maximum,index);
        }
        const uint64_t span=uint64_t(maximum)-minimum+1;
        if(span<=used*3/4&&used<=UINT_MAX/sizeof(uint32_t)) {
            static std::vector<uint32_t> remapped;
            remapped.resize(used);
            vertices.resize(size_t(span));
            for(size_t i=0;i<vertices.size();++i)vertices[i]=reader.read(size_t(minimum)+i);
            for(size_t i=0;i<used;++i)remapped[i]=readIndex(i)-minimum;
            submitIndexed11(vertices,remapped);
            vertices.clear();return;
        }
    }
    vertices.resize(size_t(count));
    for(size_t i=0;i<vertices.size();++i)vertices[i]=reader.read(readIndex(i));
    submit(mode,vertices);vertices.clear();
}
void glDepthFunc(GLenum value){state.depthFunc=value;}void glDepthMask(GLboolean value){state.depthWrite=value!=0;}
void glBlendFunc(GLenum src,GLenum dst){state.src=src;state.dst=dst;}void glAlphaFunc(GLenum func,GLclampf ref){state.alphaFunc=func;state.alphaRef=ref;}
void glPolygonMode(GLenum,GLenum mode){state.polygon=mode;}void glPolygonOffset(GLfloat factor,GLfloat units){state.offsetFactor=factor;state.offset=units;}void glCullFace(GLenum face){state.cull=face;}
void glFrontFace(GLenum winding) {
    if(winding!=GL_CCW&&winding!=GL_CW){lastError=GL_INVALID_ENUM;return;}
    state.frontFace=winding;
}
void glLineWidth(GLfloat value){state.line=value;}void glPointSize(GLfloat value){state.point=value;}void glShadeModel(GLenum value){state.shade=value;}void glHint(GLenum,GLenum){}
void glFogf(GLenum key,GLfloat value){if(key==GL_FOG_START)state.fogStart=value;else if(key==GL_FOG_END)state.fogEnd=value;}void glFogi(GLenum key,GLint value){if(key==GL_FOG_MODE)state.fogMode=value;}void glFogfv(GLenum key,const GLfloat* p){if(key==GL_FOG_COLOR)std::copy_n(p,4,state.fog.begin());}
void glLightModelfv(GLenum key,const GLfloat* p){if(key==GL_LIGHT_MODEL_AMBIENT)std::copy_n(p,4,state.ambient.begin());}
void glLightfv(GLenum light,GLenum key,const GLfloat* p){if(light!=GL_LIGHT0)return;if(key==GL_DIFFUSE)std::copy_n(p,4,state.lightDiffuse.begin());else if(key==GL_POSITION){const auto& m=matrices[0].back();for(int row=0;row<4;++row){state.lightPosition[row]=0;for(int k=0;k<4;++k)state.lightPosition[row]+=m[k*4+row]*p[k];}}}
void glMaterialf(GLenum,GLenum,GLfloat){}void glMaterialfv(GLenum,GLenum,const GLfloat*){}void glColorMaterial(GLenum,GLenum){}
GLuint glGenLists(GLsizei range){GLuint first=nextList;nextList+=std::max(0,range);return first;}
void glDeleteLists(GLuint list,GLsizei range){for(int i=0;i<range;++i){auto it=glyphs.find(list+i);if(it!=glyphs.end()){glDeleteTextures(1,&it->second.texture);glyphs.erase(it);}}}
void glListBase(GLuint base){state.listBase=base;}
void glRasterPos2f(GLfloat x,GLfloat y){Matrix m=multiply(matrices[1].back(),matrices[0].back());float c[4];for(int r=0;r<4;++r)c[r]=m[r]*x+m[4+r]*y+m[12+r];if(c[3]==0)return;state.rasterX=state.viewport[0]+(c[0]/c[3]+1)*state.viewport[2]*.5f;state.rasterY=state.viewport[1]+(c[1]/c[3]+1)*state.viewport[3]*.5f;state.rasterZ=c[2]/c[3];}
void glRasterPos2i(GLint x,GLint y){glRasterPos2f(float(x),float(y));}
// Bitmap text and the legacy raster canvas are textured quads, never framebuffer readbacks.
static void bitmapQuad(GLuint texture,float x,float y,float w,float h,bool topDown){
    State saved=state;Shader* oldSurface=surface;surface=nullptr;
    auto oldMv=matrices[0].back(),oldProj=matrices[1].back();
    state.matrixMode=GL_MODELVIEW;glLoadIdentity();state.matrixMode=GL_PROJECTION;glLoadIdentity();
    glOrtho(state.viewport[0],state.viewport[0]+state.viewport[2],state.viewport[1],state.viewport[1]+state.viewport[3],-1,1);
    state.texture=texture;state.enabled.insert(GL_TEXTURE_2D);state.enabled.erase(GL_LIGHTING);state.enabled.erase(GL_FOG);
    glBegin(GL_QUADS);glTexCoord2f(0,topDown?1.f:0.f);glVertex3f(x,y,-state.rasterZ);glTexCoord2f(1,topDown?1.f:0.f);glVertex3f(x+w,y,-state.rasterZ);glTexCoord2f(1,topDown?0.f:1.f);glVertex3f(x+w,y+h,-state.rasterZ);glTexCoord2f(0,topDown?0.f:1.f);glVertex3f(x,y+h,-state.rasterZ);glEnd();
    matrices[0].back()=oldMv;matrices[1].back()=oldProj;state=saved;surface=oldSurface;
}
BOOL wglUseFontBitmapsW(HDC dc,DWORD first,DWORD count,DWORD base){
    const GLuint oldTexture=state.texture;const Client oldClient=client;client.alignment=1;client.rowLength=0;
    MAT2 transform{{0,1},{0,0},{0,0},{0,1}};
    for(DWORD i=0;i<count;++i){GLYPHMETRICS metrics{};DWORD size=GetGlyphOutlineW(dc,first+i,GGO_GRAY8_BITMAP,&metrics,0,nullptr,&transform);
        if(size==GDI_ERROR){glDeleteLists(base,GLsizei(i));state.texture=oldTexture;client=oldClient;return FALSE;}
        Glyph glyph;glyph.width=int(metrics.gmBlackBoxX);glyph.height=int(metrics.gmBlackBoxY);glyph.advance=metrics.gmCellIncX;glyph.originX=int(metrics.gmptGlyphOrigin.x);glyph.originY=int(metrics.gmptGlyphOrigin.y);
        if(size&&glyph.width&&glyph.height){std::vector<unsigned char> data(size);GetGlyphOutlineW(dc,first+i,GGO_GRAY8_BITMAP,&metrics,size,data.data(),&transform);
            std::vector<unsigned char> rgba(size_t(glyph.width)*glyph.height*4,255);size_t pitch=(glyph.width+3)&~size_t(3);
            for(int y=0;y<glyph.height;++y)for(int x=0;x<glyph.width;++x)rgba[(size_t(y)*glyph.width+x)*4+3]=static_cast<unsigned char>(std::min(255,int(data[size_t(y)*pitch+x])*255/64));
            glGenTextures(1,&glyph.texture);glBindTexture(GL_TEXTURE_2D,glyph.texture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,glyph.width,glyph.height,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());}
        glyphs[base+i]=glyph;
    }state.texture=oldTexture;client=oldClient;return TRUE;
}
void glCallLists(GLsizei n,GLenum type,const GLvoid* p){if(type!=GL_UNSIGNED_BYTE||!p)return;for(int i=0;i<n;++i){auto it=glyphs.find(state.listBase+static_cast<const unsigned char*>(p)[i]);if(it==glyphs.end())continue;const auto& g=it->second;if(g.texture)bitmapQuad(g.texture,state.rasterX+g.originX,state.rasterY+g.originY-g.height,float(g.width),float(g.height),true);state.rasterX+=g.advance;}}
void glDrawPixels(GLsizei w,GLsizei h,GLenum format,GLenum type,const GLvoid* p){State saved=state;GLuint texture;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,format,type,p);glColor4f(1,1,1,1);bitmapQuad(texture,state.rasterX,state.rasterY,float(w),float(h),false);glDeleteTextures(1,&texture);state=saved;}
void glFlush(){if(dx11.context)dx11.context->Flush();}
void glFinish(){
    if(dx11.context){
        D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};
        ComPtr<ID3D11Query> query;
        if(SUCCEEDED(dx11.device->CreateQuery(&desc,query.GetAddressOf()))){
            dx11.context->End(query.Get());
            dx11.context->Flush();
            while(dx11.context->GetData(query.Get(),nullptr,0,0)==S_FALSE)SwitchToThread();
        }
        return;
    }
    if(!device)return;IDirect3DQuery9* query=nullptr;if(SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_EVENT,&query))){query->Issue(D3DISSUE_END);while(query->GetData(nullptr,0,D3DGETDATA_FLUSH)==S_FALSE){if(device->TestCooperativeLevel()!=D3D_OK)break;SwitchToThread();}release(query);}}
}

#include "DirectxShadows.h"
#include "Directx11Temporal.h"

namespace VcsDx11 {
bool active(){return VcsDx::direct3D11();}

void resetMoon() {
    using namespace VcsDx;
    if(!dx11.context||!dx11.moonConstants)return;
    Dx11MoonConstants disabled{};
    dx11.context->UpdateSubresource(dx11.moonConstants.Get(),0,nullptr,&disabled,0,0);
}

bool beginMoon(const CAeroNightLight& light,const CAeroMoonShadowFrame& frame,unsigned size){
    using namespace VcsDx;
    if(!dx11.device||!light.active||size==0||size>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||
            !frame.depthHalfExtent||drawingMoon11||environmentCaptureActive||!ready11())return false;
    const Matrix& camera=matrices[0].back();
    Matrix inverse{};
    if(!UnderwaterInverseViewProjection(identity().data(),camera.data(),inverse))return false;
    Dx11MoonConstants data{};
    data.eyeToLight=multiply(multiply(frame.projection,frame.view),inverse);
    for(unsigned axis=0;axis<3;++axis) {
        data.direction[axis]=camera[axis]*light.direction[0]+camera[axis+4]*light.direction[1]+camera[axis+8]*light.direction[2];
        data.strength[axis]=light.direct[axis];data.ambient[axis]=light.ambient[axis];
    }
    data.direction[3]=1.f;data.filter={1.f/size,light.shadowStrength,0,0};
    ID3D11ShaderResourceView* unbound=nullptr;
    dx11.context->PSSetShaderResources(2,1,&unbound);
    if(!dx11.moonDepth||dx11.moonSize!=size) {
        ComPtr<ID3D11ShaderResourceView> view;
        ComPtr<ID3D11DepthStencilView> depth;
        const HRESULT result=dx11.createDepth(size,size,depth,&view);
        if(FAILED(result)){
            data.filter[1]=0;
            dx11.context->UpdateSubresource(dx11.moonConstants.Get(),0,nullptr,&data,0,0);
            diagnostic="Could not allocate the Direct3D 11 moon shadow map.";
            return false;
        }
        dx11.moonView=std::move(view);dx11.moonDepth=std::move(depth);dx11.moonSize=size;
    }
    dx11.context->UpdateSubresource(dx11.moonConstants.Get(),0,nullptr,&data,0,0);
    beforeMoonState11=state;beforeMoonSurface11=surface;
    matrices[0].push_back(frame.view);matrices[1].push_back(frame.projection);
    state={};state.matrixMode=GL_MODELVIEW;state.viewport={0,0,int(size),int(size)};
    state.enabled={GL_DEPTH_TEST};state.depthFunc=GL_LESS;state.depthWrite=true;
    state.colorWrite={false,false,false,false};
    surface=nullptr;renderTargetWidth=int(size);renderTargetHeight=int(size);drawingMoon11=true;
    shadowDrawDepth11=dx11.moonDepth.Get();
    dx11.context->OMSetRenderTargets(0,nullptr,shadowDrawDepth11);
    dx11.context->ClearDepthStencilView(shadowDrawDepth11,D3D11_CLEAR_DEPTH,1,0);
    return true;
}

void endMoon(){
    using namespace VcsDx;
    if(!drawingMoon11)return;
    dx11.bindMain();
    matrices[0].pop_back();matrices[1].pop_back();state=beforeMoonState11;surface=beforeMoonSurface11;
    renderTargetWidth=renderTargetHeight=0;drawingMoon11=false;shadowDrawDepth11=nullptr;
}

void disableClusterLights() {
    VcsDx::clusterLights11.disable();
}

void setClusterLights(const std::vector<CAeroClusterLight>& lights,
    const float* view,const float* projection) {
    using namespace VcsDx;
    clusterLights11.prepare(dx11.device.Get(),dx11.context.Get(),lights,view,projection,
        state.viewport[2],state.viewport[3]);
}

void setAeroMaterialLights(const CAeroMaterialLights& frame) {
    using namespace VcsDx;
    if(!dx11.context||!dx11.localLights)return;
    struct alignas(16) Constants {
        std::array<UINT,4> header;
        std::array<Float4,8> positionRange,colorCutoff,directionWet;
    };
    static_assert(sizeof(Constants)==400);
    const Constants data{{std::min(frame.count,8u),0,0,0},frame.positionsAndRadii,frame.colorsAndCutoffs,frame.directionsAndWet};
    dx11.context->UpdateSubresource(dx11.localLights.Get(),0,nullptr,&data,0,0);
}

void drawAeroVolumes(const CAeroLocalVolumeLight* lights,unsigned count,const float* projection,const float* view,
    const std::array<float,3>& shafts) {
    using namespace VcsDx;
    using namespace D3d11Bytecode;
    if(!dx11.device||(count&&!lights)||environmentCaptureActive||drawingMoon11||!ready11())return;
    const bool directional=std::max({shafts[0],shafts[1],shafts[2]})>.001f&&shadowFrames.valid&&dx11.moonView;
    if(!count&&!directional)return;
    Dx11ShaftConstants sunlight{};
    if(directional) {
        sunlight.eyeToShadow=shadowData11.cascades;
        sunlight.splits=shadowData11.splits;
        sunlight.direction=shadowData11.direction;
        sunlight.color={shafts[0],shafts[1],shafts[2],shadowData11.parameters[0]};
    }
    const Dx11VolumeShaders shaders11{{VSFullscreen.data(),VSFullscreen.size()},
        {PSVolume.data(),PSVolume.size()},{PSComposite.data(),PSComposite.size()}};
    if(!volume11.draw(dx11.device.Get(),dx11.context.Get(),dx11.color.Get(),dx11.depthView.Get(),
        viewport11(),shaders11,lights,count,projection,view,directional?&sunlight:nullptr,dx11.moonView.Get()))
        diagnostic="Direct3D 11 could not submit the Aero volume pass.";
}
}
