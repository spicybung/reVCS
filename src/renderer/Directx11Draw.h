// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

using Float4=std::array<float,4>;
// # Keep these in the same order as MaterialState in revcs_material.hlsl.
struct alignas(16) Dx11MaterialConstants {
    Matrix mvp,modelView;
    Float4 ambient,lightDirection,lightColor,fog,fogParameters,material,surface;
    Float4 dualScale,envRight,envUp,envBack,constantVertexColor,aeroSurface,aeroUpEye,detailSettings,parallax;
    Matrix ultraEyeToWorld;
    Float4 ultraMaterial,ultraWeather,ultraProbeOrigin,ultraProbeMin,ultraProbeMax;
    std::array<Float4,4> ultraProbeIrradiance;
};
static_assert(sizeof(Dx11MaterialConstants)==592);
static_assert(sizeof(Vertex)==44 && offsetof(Vertex,color)==24 && offsetof(Vertex,u1)==36);
Direct3D11Device dx11;
bool inspectionRendering11=false;
bool directGameplayRendering11=false;
struct alignas(16) Dx11RayShadowConstants {
    UINT nodeCount;
    float maxDistance;
    std::array<float,2> padding;
};
static_assert(sizeof(Dx11RayShadowConstants)==16);
ComPtr<ID3D11ShaderResourceView> rayShadowNodes11,rayShadowTriangles11;
ComPtr<ID3D11Buffer> rayShadowConstants11;
bool rayShadowFrame11=false;
struct Dx11ActorRayShadowData {
    ComPtr<ID3D11Buffer> nodes,triangles,constants;
    ComPtr<ID3D11ShaderResourceView> nodeView,triangleView;
    unsigned actorCount=0;
    bool active=false;
};
Dx11ActorRayShadowData actorRayShadow11;
std::string geometryValidation11;
AeroClusterBufferDx11 clusterLights11;
bool waterScene11=false;
Matrix waterInverseViewProjection11{};
Float4 surfaceSettings11{},upEye11{},palmDetailLight11{};
Matrix ultraEyeToWorld11{};
Float4 ultraMaterial11{},ultraWeather11{},ultraProbeOrigin11{},ultraProbeMin11{},ultraProbeMax11{};
std::array<Float4,4> ultraProbeIrradiance11{};
GLuint ultraProbeTexture11=0;
ComPtr<ID3D11Texture2D> ultraDiffuseTexture11;
ComPtr<ID3D11ShaderResourceView> ultraDiffuseView11;
ComPtr<ID3D11Buffer> ultraDiffuseConstants11;
std::array<Float4,2> ultraDiffuseState11{};
uint64_t ultraDiffuseGeneration11=0;
IDirect3DTexture9* ultraDiffuseTexture9=nullptr;
uint64_t ultraDiffuseGeneration9=0;
std::array<Float4,17> ultraFrame9{};
ComPtr<ID3D11Texture2D> ultraCloudTexture11;
ComPtr<ID3D11ShaderResourceView> ultraCloudView11;
ComPtr<ID3D11Buffer> ultraCloudConstants11;
std::array<Float4,2> ultraCloudState11{};
IDirect3DTexture9* ultraCloudTexture9=nullptr;
uint64_t ultraCloudGeneration=0;
GLuint detailTexture11=0;
float pomDepth11=0.f,worldPerEye11=1.f;
std::array<float,2> hullLight11{};
struct alignas(16) Dx11MoonConstants {
    Matrix eyeToLight;
    Float4 direction,strength,ambient,filter;
    std::array<Matrix,3> cascades;
    Float4 splits,parameters;
    Matrix actor;
    Float4 actorLight;
};
static_assert(sizeof(Dx11MoonConstants)==432);
static_assert(offsetof(Dx11MoonConstants,cascades)==128);
Dx11MoonConstants shadowData11{};
CAeroCascades shadowFrames;
struct ShadowTarget9 {
    IDirect3DTexture9* texture=nullptr;
    IDirect3DSurface9* color=nullptr;
    IDirect3DSurface9* depth=nullptr;
    unsigned size=0;
};
ShadowTarget9 worldShadow9,actorShadow9;
Shader shadowCaster9;
bool aeroShadowDrawing=false;
unsigned aeroShadowSize=0;
bool shadowPreviousTexture=false;
GLuint shadowPreviousDualTexture=0;
IDirect3DSurface9* shadowPreviousColor9=nullptr;
IDirect3DSurface9* shadowPreviousDepth9=nullptr;
D3DVIEWPORT9 shadowPreviousViewport9{};
void releaseAeroShadows9();
void bindAeroShadows9();
bool drawingMoon11=false;
ID3D11DepthStencilView* shadowDrawDepth11=nullptr;
bool surfaceTessellationRequested11=false;
bool preparedWorldGeometry11=false;
bool softParticleFrame11=false,softParticleMaterial11=false;
CParticleCompute11 particleFlow11;
std::array<float,8> softParticleData11{};
State beforeMoonState11{};
Shader* beforeMoonSurface11=nullptr;
Dx11VolumePass volume11;
ComPtr<ID3D11RenderTargetView> environmentColor11;
ComPtr<ID3D11DepthStencilView> environmentDepth11;

struct AuxiliaryEnvironmentTarget {
    GLuint texture=0;
    IDirect3DSurface9* depth=nullptr;
    D3DFORMAT format=D3DFMT_UNKNOWN;
    int size=0;
    ComPtr<ID3D11RenderTargetView> color11;
    ComPtr<ID3D11DepthStencilView> depth11;
    void swapActive() {
        std::swap(texture,environmentTexture);std::swap(depth,environmentDepth);
        std::swap(format,environmentDepthFormat);std::swap(size,environmentFaceSize);
        color11.Swap(environmentColor11);depth11.Swap(environmentDepth11);
    }
};
std::array<AuxiliaryEnvironmentTarget,4> auxiliaryEnvironmentTargets;
int activeAuxiliaryEnvironment=-1;
void releaseAuxiliaryEnvironmentTargets() {
    if(activeAuxiliaryEnvironment>=0)endAuxiliaryEnvironmentCapture();
    for(auto& target:auxiliaryEnvironmentTargets) {
        const auto found=textures.find(target.texture);
        if(found!=textures.end()){release(found->second.object);textures.erase(found);}
        release(target.depth);target.color11.Reset();target.depth11.Reset();
        target.texture=0;target.size=0;target.format=D3DFMT_UNKNOWN;
    }
}

ComPtr<ID3D11RasterizerState> raster11;
ComPtr<ID3D11BlendState> blending11;
ComPtr<ID3D11DepthStencilState> testing11;
std::array<ComPtr<ID3D11SamplerState>,3> samplers11;
D3D11_RASTERIZER_DESC lastRaster11{};
D3D11_BLEND_DESC lastBlend11{};
D3D11_DEPTH_STENCIL_DESC lastTesting11{};
std::array<D3D11_SAMPLER_DESC,3> lastSample11{};

D3D11_VIEWPORT viewport11() {
    const int w=renderTargetWidth?renderTargetWidth:int(dx11.width);
    const int h=renderTargetHeight?renderTargetHeight:int(dx11.height);
    const auto& v=state.viewport;
    const int left=std::clamp(v[0],0,w-1),top=std::clamp(h-v[1]-v[3],0,h-1);
    return {float(left),float(top),float(std::clamp(v[2],1,w-left)),
            float(std::clamp(v[3],1,h-top)),0.0f,1.0f};
}

struct GeometryTargets11 {
    ID3D11RenderTargetView* color;
    ID3D11DepthStencilView* depth;
};

GeometryTargets11 geometryTargets11() {
    if(drawingMoon11)return {nullptr,shadowDrawDepth11};
    if(environmentCaptureActive)return {environmentColor11.Get(),environmentDepth11.Get()};
    return {dx11.color.Get(),softParticleFrame11?dx11.waterReadDepth.Get():dx11.depth.Get()};
}

void bindGeometryTargets11() {
    const auto targets=geometryTargets11();
    if(!softParticleFrame11) {
        ID3D11ShaderResourceView* empty=nullptr;
        dx11.context->PSSetShaderResources(10,1,&empty);
    }
    dx11.context->OMSetRenderTargets(targets.color?1u:0u,
        targets.color?&targets.color:nullptr,targets.depth);
}

bool ready11() {
    if(inScene)return true;
    RECT area{};
    if(!GetClientRect(window,&area)||area.right<=0||area.bottom<=0)return false;
    if(!environmentCaptureActive)check(dx11.resize(UINT(area.right),UINT(area.bottom)),"Direct3D 11 resize");
    bindGeometryTargets11();
    inScene=true;
    return true;
}

#include "TessellationTiming.h"
bool tessellationReady11=false;
struct Dx11TessellationConstants {
    Matrix projection;
    Float4 viewport,parameters,up;
};
static_assert(sizeof(Dx11TessellationConstants)==7*16);
D3D11_PRIMITIVE_TOPOLOGY tessellationTopology11(D3D11_PRIMITIVE_TOPOLOGY topology,bool allowed=true) {
    auto* context=dx11.context.Get();
    const bool active=allowed&&tessellationReady11&&topology==D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    context->HSSetShader(active?dx11.tessellationHull.Get():nullptr,nullptr,0);
    context->DSSetShader(active?dx11.tessellationDomain.Get():nullptr,nullptr,0);
    if(!active)return topology;
    const auto viewport=viewport11();
    const float actor=surfaceKind11==eShaderKind::Pedestrian?1.f:
        surfaceKind11==eShaderKind::Vehicle?2.f:0.f;
    const auto detail=textures.find(detailTexture11);
    ID3D11ShaderResourceView* height=detail!=textures.end()?detail->second.native11.view.Get():nullptr;
    const auto diffuse=textures.find(state.texture);
    ID3D11ShaderResourceView* color=diffuse!=textures.end()?diffuse->second.native11.view.Get():nullptr;
    Dx11TessellationConstants data{matrices[1].back(),{viewport.Width,viewport.Height,6,actor},
        {worldPerEye11,ultraMaterial11[1],height?1.f:0.f,surfaceSettings11[2]},upEye11};
    context->UpdateSubresource(dx11.tessellationConstants.Get(),0,nullptr,&data,0,0);
    context->HSSetConstantBuffers(7,1,dx11.tessellationConstants.GetAddressOf());
    context->DSSetConstantBuffers(7,1,dx11.tessellationConstants.GetAddressOf());
    context->DSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
    context->DSSetShaderResources(0,1,&color);context->DSSetShaderResources(3,1,&height);
    context->DSSetSamplers(0,1,samplers11[0].GetAddressOf());
    context->DSSetSamplers(3,1,samplers11[2].GetAddressOf());
    return D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST;
}

ID3D11SamplerState* textureSampler11(unsigned slot,const Texture* tex,bool clampStage,
    bool anisotropic,bool allowMipBias) {
    D3D11_SAMPLER_DESC desc{};
    desc.AddressU=tex&&tex->wrapS==GL_REPEAT&&!clampStage?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.AddressV=tex&&tex->wrapT==GL_REPEAT&&!clampStage?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;desc.ComparisonFunc=D3D11_COMPARISON_ALWAYS;
    desc.MaxAnisotropy=1;
    const GLint min=tex?tex->minFilter:GL_LINEAR;
    const bool minLinear=min==GL_LINEAR||min==GL_LINEAR_MIPMAP_NEAREST||min==GL_LINEAR_MIPMAP_LINEAR;
    const bool magLinear=!tex||tex->magFilter==GL_LINEAR;
    const bool mipLinear=min==GL_LINEAR_MIPMAP_LINEAR||min==GL_NEAREST_MIPMAP_LINEAR;
    desc.Filter=static_cast<D3D11_FILTER>((minLinear?0x10:0)|(magLinear?0x04:0)|(mipLinear?1:0));
    desc.MaxLOD=tex&&tex->native11.levels&&min!=GL_LINEAR&&min!=GL_NEAREST?float(tex->native11.levels-1):0.f;
    if(graphicsQualityTarget&&anisotropic&&tex){
        desc.MaxAnisotropy=UINT(RequestedAnisotropy(graphicsQuality,true,16.f));
        if(desc.MaxAnisotropy>1)desc.Filter=D3D11_FILTER_ANISOTROPIC;
    }
    if(allowMipBias&&graphicsQualityTarget&&tex&&tex->native11.levels>1&&desc.MaxLOD>0.f)
        desc.MipLODBias=ultraDlssMipBias();
    if(!samplers11[slot]||std::memcmp(&desc,&lastSample11[slot],sizeof(desc))) {
        check(dx11.device->CreateSamplerState(&desc,samplers11[slot].ReleaseAndGetAddressOf()),"Direct3D 11 sampler");
        lastSample11[slot]=desc;
    }
    return samplers11[slot].Get();
}

void applyState11(const Float4& vertexColor={0,0,0,-1}) {
    auto context=dx11.context.Get();
    tessellationReady11=false;
    context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);
    ID3D11ShaderResourceView* emptyDomain=nullptr;
    context->DSSetShaderResources(0,1,&emptyDomain);context->DSSetShaderResources(3,1,&emptyDomain);
    bindGeometryTargets11();
    auto device11=dx11.device.Get();
    const auto viewport=viewport11();
    context->RSSetViewports(1,&viewport);
    const int height=renderTargetHeight?renderTargetHeight:int(dx11.height);
    const auto& s=state.scissor;
    const D3D11_RECT rect{s[0],height-s[1]-s[3],s[0]+s[2],height-s[1]};
    context->RSSetScissorRects(1,&rect);
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode=state.polygon==GL_LINE?D3D11_FILL_WIREFRAME:D3D11_FILL_SOLID;
    raster.CullMode=!enabled(GL_CULL_FACE)?D3D11_CULL_NONE:
        state.cull==GL_FRONT?D3D11_CULL_FRONT:D3D11_CULL_BACK;
    raster.FrontCounterClockwise=state.frontFace==GL_CCW;
    raster.DepthClipEnable=TRUE;raster.ScissorEnable=enabled(GL_SCISSOR_TEST);
    if(enabled(GL_POLYGON_OFFSET_FILL)){
        raster.DepthBias=int(std::lround(state.offset));raster.SlopeScaledDepthBias=state.offsetFactor;
    }
    if(!raster11||std::memcmp(&raster,&lastRaster11,sizeof(raster))) {
        check(device11->CreateRasterizerState(&raster,raster11.ReleaseAndGetAddressOf()),"Direct3D 11 rasterizer state");
        lastRaster11=raster;
    }
    context->RSSetState(raster11.Get());
    D3D11_DEPTH_STENCIL_DESC test{};
    test.DepthEnable=enabled(GL_DEPTH_TEST);
    const bool compositeWater=waterScene11&&surface==aeroWaterShader;
    test.DepthWriteMask=!softParticleFrame11&&(state.depthWrite||compositeWater||state.worldCutout)?
        D3D11_DEPTH_WRITE_MASK_ALL:D3D11_DEPTH_WRITE_MASK_ZERO;
    test.DepthFunc=static_cast<D3D11_COMPARISON_FUNC>(comparison(state.depthFunc));
    test.StencilEnable=enabled(GL_STENCIL_TEST);
    test.StencilReadMask=BYTE(state.stencilReadMask);test.StencilWriteMask=BYTE(state.stencilWriteMask);
    test.FrontFace.StencilFunc=static_cast<D3D11_COMPARISON_FUNC>(comparison(state.stencilFunc));
    test.FrontFace.StencilFailOp=static_cast<D3D11_STENCIL_OP>(stencilOperation(state.stencilFail));
    test.FrontFace.StencilDepthFailOp=static_cast<D3D11_STENCIL_OP>(stencilOperation(state.stencilDepthFail));
    test.FrontFace.StencilPassOp=static_cast<D3D11_STENCIL_OP>(stencilOperation(state.stencilDepthPass));
    test.BackFace=test.FrontFace;
    if(!testing11||std::memcmp(&test,&lastTesting11,sizeof(test))) {
        check(device11->CreateDepthStencilState(&test,testing11.ReleaseAndGetAddressOf()),"Direct3D 11 depth and stencil state");
        lastTesting11=test;
    }
    context->OMSetDepthStencilState(testing11.Get(),UINT(state.stencilReference)&255);
    D3D11_BLEND_DESC blendDesc{};
    auto& target=blendDesc.RenderTarget[0];
    target.BlendEnable=!state.worldCutout&&enabled(GL_BLEND);
    target.SrcBlend=static_cast<D3D11_BLEND>(blend(state.src));
    target.DestBlend=static_cast<D3D11_BLEND>(blend(state.dst));
    const auto alpha=[](D3D11_BLEND value) {
        switch(value){
        case D3D11_BLEND_SRC_COLOR:return D3D11_BLEND_SRC_ALPHA;
        case D3D11_BLEND_INV_SRC_COLOR:return D3D11_BLEND_INV_SRC_ALPHA;
        case D3D11_BLEND_DEST_COLOR:return D3D11_BLEND_DEST_ALPHA;
        case D3D11_BLEND_INV_DEST_COLOR:return D3D11_BLEND_INV_DEST_ALPHA;
        default:return value;
        }
    };
    target.SrcBlendAlpha=alpha(target.SrcBlend);target.DestBlendAlpha=alpha(target.DestBlend);
    target.BlendOp=target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    for(unsigned i=0;i<4;++i)if(state.colorWrite[i])target.RenderTargetWriteMask|=BYTE(1u<<i);
    if(!blending11||std::memcmp(&blendDesc,&lastBlend11,sizeof(blendDesc))) {
        check(device11->CreateBlendState(&blendDesc,blending11.ReleaseAndGetAddressOf()),"Direct3D 11 blending");
        lastBlend11=blendDesc;
    }
    context->OMSetBlendState(blending11.Get(),nullptr,UINT_MAX);
    ID3D11ShaderResourceView* views[3]{};
    ID3D11SamplerState* boundSamplers[3]{};
    const bool directFixedFunction=directGameplayRendering11&&!surface;
    const bool simple=!surface&&!drawingMoon11&&!environmentCaptureActive&&!softParticleFrame11&&
        (inspectionRendering11||directFixedFunction||(!enabled(GL_LIGHTING)&&!enabled(GL_FOG)));
    const float fogStart=surface?constants[44]:state.fogStart;
    const float fogEnd=surface?constants[45]:state.fogEnd;
    const bool validFog=std::isfinite(fogStart)&&std::isfinite(fogEnd)&&
        fogStart>=0.f&&fogEnd>fogStart+.0001f;
    const std::array<GLuint,3> textureIds{state.texture,simple?0u:surfaceDualTexture,simple?0u:detailTexture11};
    for(unsigned slot=0;slot<textureIds.size();++slot) {
        if(simple&&slot>0)continue;
        if(slot==2 && (!textureIds[slot] || drawingMoon11))continue;
        const auto it=textures.find(textureIds[slot]);
        const auto* tex=it!=textures.end()?&it->second:nullptr;
        if(tex&&(slot==2 || (slot==1?surface!=nullptr:enabled(GL_TEXTURE_2D))))
            views[slot]=tex->native11.view.Get();
        const bool clampStage=slot==1&&(constants[56]==2.f||constants[56]==4.f);
        boundSamplers[slot]=textureSampler11(slot,tex,clampStage,surface&&!surface->psp,
            surface&&!environmentCaptureActive&&!aeroShadowDrawing);
    }
    if(surface==aeroWaterShader) {
        views[1]=dx11.reaction.view.Get();
        boundSamplers[1]=dx11.linearClamp.Get();
        const auto spectrum=textures.find(waterSpectrumTexture);
        ID3D11ShaderResourceView* spectralView=spectrum!=textures.end()?spectrum->second.native11.view.Get():nullptr;
        context->PSSetShaderResources(2,1,&spectralView);
        context->PSSetSamplers(2,1,dx11.linearWrap.GetAddressOf());
        const auto reflection=textures.find(waterPlanarTexture);
        views[2]=reflection!=textures.end()?reflection->second.native11.view.Get():nullptr;
        boundSamplers[2]=dx11.linearClamp.Get();
    }
    context->PSSetShaderResources(0,2,views);
    context->PSSetSamplers(0,2,boundSamplers);
    context->PSSetShaderResources(3,1,&views[2]);
    if(views[2])context->PSSetSamplers(3,1,&boundSamplers[2]);
    if(simple) {
        Dx11MaterialConstants draw{};
        draw.envRight[3]=state.worldCutout?1.f:0.f;
        draw.constantVertexColor=vertexColor;
        draw.modelView=matrices[0].back();
        draw.mvp=multiply(matrices[1].back(),draw.modelView);
        draw.material[0]=views[0]&&(!surface||surfaceUsesTexture)?1.f:0.f;
        draw.surface[3]=!surface&&state.texEnv==GL_REPLACE?1.f:0.f;
        if(!inspectionRendering11&&enabled(GL_FOG)&&validFog) {
            draw.fogParameters={fogStart,fogEnd,1.f,-1.f};
            draw.fog=state.fog;
        }
        draw.fogParameters[3]=enabled(GL_ALPHA_TEST)?state.alphaRef:-1.f;
        draw.dualScale[3]=float(state.alphaFunc);
        context->UpdateSubresource(dx11.material.Get(),0,nullptr,&draw,0,0);
        context->IASetInputLayout(dx11.layout.Get());
        context->VSSetShader(dx11.vertexShader.Get(),nullptr,0);
        context->PSSetShader(dx11.inspectionPixelShader.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
        context->PSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
        return;
    }
    if(drawingMoon11) {
        Dx11MaterialConstants draw{};
        draw.envRight[3]=state.worldCutout?1.f:0.f;
        draw.constantVertexColor=vertexColor;
        draw.modelView=matrices[0].back();
        draw.mvp=multiply(matrices[1].back(),draw.modelView);
        draw.material[0]=views[0]&&(!surface||surfaceUsesTexture)?1.f:0.f;
        draw.fogParameters[3]=enabled(GL_ALPHA_TEST)?state.alphaRef:-1.f;
        draw.dualScale[3]=float(state.alphaFunc);
        context->UpdateSubresource(dx11.material.Get(),0,nullptr,&draw,0,0);
        context->IASetInputLayout(dx11.layout.Get());
        context->VSSetShader(dx11.vertexShader.Get(),nullptr,0);
        context->PSSetShader(dx11.moonCaster.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
        context->PSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
        return;
    }
    if(surface==aeroWaterShader) {
        std::array<float,148> waterState{};
        const Matrix& mv=matrices[0].back();
        const Matrix mvp=multiply(matrices[1].back(),mv);
        std::copy(mv.begin(),mv.end(),waterState.begin());
        std::copy(mvp.begin(),mvp.end(),waterState.begin()+16);
        std::copy(aeroWaterConstants.begin(),aeroWaterConstants.end(),waterState.begin()+56);
        if(waterScene11) {
            std::copy(waterInverseViewProjection11.begin(),waterInverseViewProjection11.end(),waterState.begin()+104);
            waterState[120]=viewport.TopLeftX;waterState[121]=viewport.TopLeftY;
            waterState[122]=viewport.Width;waterState[123]=viewport.Height;
            waterState[124]=1.f/dx11.width;waterState[125]=1.f/dx11.height;
            waterState[126]=1.f;
            waterState[127]=underwaterFrame.halloweenSeabedGlow&&!underwaterFrame.lava?1.f:0.f;
        }
        std::copy(waterPlanarConstants.begin(),waterPlanarConstants.end(),waterState.begin()+128);
        if(waterState[146]>.5f&&waterEnvironmentTexture) {
            const auto sky=textures.find(waterEnvironmentTexture);
            if(sky!=textures.end()&&sky->second.native11.view) {
                context->PSSetShaderResources(6,1,sky->second.native11.view.GetAddressOf());
                context->PSSetSamplers(6,1,dx11.linearClamp.GetAddressOf());
                waterState[147]=1.f;
            }
        }
        dx11.water.bind(context,waterState.data());return;
    }
    if(surface&&(surface->psp||surface->ps2||surface->neo)) {
        std::array<float,148> native{};
        std::copy(constants.begin(),constants.end(),native.begin());
        const auto& mv=matrices[0].back();
        const auto mvp=multiply(matrices[1].back(),mv);
        std::copy(mv.begin(),mv.end(),native.begin());
        std::copy(mvp.begin(),mvp.end(),native.begin()+16);
        native[46]=views[0]&&surfaceUsesTexture?1.f:0.f;
        native[50]=state.alphaRef;native[51]=enabled(GL_ALPHA_TEST)?1.f:0.f;
        native[140]=float(static_cast<int>(surfaceKind11));native[141]=surfaceVcs11?1.f:0.f;
        native[142]=enabled(GL_ALPHA_TEST)?float(state.alphaFunc):0.f;native[143]=state.alphaRef;
        std::copy(vertexColor.begin(),vertexColor.end(),native.begin()+144);
        if(surface->psp){
            const auto raster=PspTextureRasterScale(int(viewport.Width),int(viewport.Height));
            native[62]=raster[0];native[63]=raster[1];
            native[76]=native[77]=native[78]=native[116]=native[117]=0;
            if(native[46]){
                const auto& t=textures.at(state.texture).native11;
                native[76]=float(t.width);native[77]=float(t.height);native[78]=float(t.levels-1);
            }
            if(views[1]){
                const auto& t=textures.at(surfaceDualTexture).native11;
                native[116]=float(t.width);native[117]=float(t.height);
            }
        }
        auto& program=surface->neo?dx11.neo:surface->psp?dx11.vcsPsp:dx11.ps2;
        program.bind(context,native.data());return;
    }
    Dx11MaterialConstants draw{};
    draw.constantVertexColor=vertexColor;
    if(views[2]) {
        draw.detailSettings=palmDetailLight11;
        draw.parallax={pomDepth11,worldPerEye11,0,0};
        if(draw.detailSettings[3]<=0.f)draw.detailSettings[3]=-1.f;
    }
    if(surface){draw.aeroSurface=surfaceSettings11;draw.aeroUpEye=upEye11;}
    if(surface==&aeroUltraHighShader&&surfaceSettings11[0]>.5f&&
        !environmentCaptureActive&&!drawingMoon11) {
        draw.ultraEyeToWorld=ultraEyeToWorld11;draw.ultraMaterial=ultraMaterial11;draw.ultraWeather=ultraWeather11;
        draw.ultraProbeOrigin=ultraProbeOrigin11;draw.ultraProbeMin=ultraProbeMin11;draw.ultraProbeMax=ultraProbeMax11;
        draw.ultraProbeIrradiance=ultraProbeIrradiance11;
        draw.parallax[2]=hullLight11[0];
        draw.parallax[3]=hullLight11[1];
        draw.ultraMaterial[2]=constants[133];
    }
    clusterLights11.bind(context,viewport,draw.ultraMaterial[0]>.5f);
    const auto probe=textures.find(ultraProbeTexture11);
    ID3D11ShaderResourceView* probeView=draw.ultraMaterial[0]>.5f&&draw.ultraMaterial[3]>.5f&&probe!=textures.end()?
        probe->second.native11.view.Get():nullptr;
    if(!probeView)draw.ultraMaterial[3]=0;
    context->PSSetShaderResources(4,1,&probeView);
    context->PSSetSamplers(4,1,dx11.linearClamp.GetAddressOf());
    if(ultraDiffuseConstants11) {
        auto diffuseState=ultraDiffuseState11;
        if(draw.ultraMaterial[0]<.5f)diffuseState[1][3]=0;
        context->UpdateSubresource(ultraDiffuseConstants11.Get(),0,nullptr,diffuseState.data(),0,0);
        context->PSSetConstantBuffers(3,1,ultraDiffuseConstants11.GetAddressOf());
    }
    ID3D11ShaderResourceView* diffuseView=draw.ultraMaterial[0]>.5f?ultraDiffuseView11.Get():nullptr;
    context->PSSetShaderResources(7,1,&diffuseView);
    if(ultraCloudConstants11) {
        auto cloudState=ultraCloudState11;
        if(draw.ultraMaterial[0]<.5f)cloudState[0][3]=0;
        context->UpdateSubresource(ultraCloudConstants11.Get(),0,nullptr,cloudState.data(),0,0);
        context->PSSetConstantBuffers(5,1,ultraCloudConstants11.GetAddressOf());
    }
    ID3D11ShaderResourceView* cloudView=draw.ultraMaterial[0]>.5f?ultraCloudView11.Get():nullptr;
    context->PSSetShaderResources(8,1,&cloudView);
    context->PSSetSamplers(8,1,dx11.linearClamp.GetAddressOf());
    draw.modelView=matrices[0].back();draw.mvp=multiply(matrices[1].back(),draw.modelView);
    const auto reg=[](unsigned offset){Float4 r{};std::copy_n(constants.begin()+offset,4,r.begin());return r;};
    draw.ambient=surface?reg(32):state.ambient;
    draw.lightColor=surface?reg(36):state.lightDiffuse;
    draw.lightDirection=surface?reg(52):state.lightPosition;
    draw.fog=surface?reg(40):state.fog;
    draw.fogParameters={validFog?fogStart:0.f,validFog?fogEnd:1.f,
        validFog&&(surface||enabled(GL_FOG))?1.f:0.f,enabled(GL_ALPHA_TEST)?state.alphaRef:-1.f};
    const bool materialLighting=surface?(constants[48]==0.f&&(constants[47]==0.f||constants[47]==2.f)):
        enabled(GL_LIGHTING);
    draw.material={views[0]&&(!surface||surfaceUsesTexture)?1.f:0.f,views[1]?constants[56]:0.f,
        views[1]?constants[57]:0.f,materialLighting?1.f:0.f};
    draw.surface={.48f,0.f,constants[60],!surface&&state.texEnv==GL_REPLACE?1.f:0.f};
    draw.dualScale={constants[58],constants[59],constants[61],float(state.alphaFunc)};
    draw.envRight=reg(64);draw.envUp=reg(68);draw.envBack=reg(72);
    draw.envRight[3]=state.worldCutout?1.f:0.f;
    const bool curvedActor=surfaceKind11==eShaderKind::Pedestrian||
        surfaceKind11==eShaderKind::Vehicle;
    // # Already split the grass on the CPU? Skip the second pass over those triangles.
    const bool reliefTerrain=draw.ultraMaterial[1]==6.f&&surfaceSettings11[2]>.5f&&views[2];
    tessellationReady11=(curvedActor||reliefTerrain)&&surfaceTessellationRequested11&&!preparedWorldGeometry11&&dx11.tessellationAvailable()&&
        draw.ultraMaterial[0]>.5f&&!drawingMoon11&&!environmentCaptureActive&&!softParticleFrame11&&
        surface&&surfaceSettings11[0]>.5f;
    context->UpdateSubresource(dx11.material.Get(),0,nullptr,&draw,0,0);
    context->IASetInputLayout(dx11.layout.Get());
    const bool softParticle=softParticleFrame11&&softParticleMaterial11&&!surface&&!drawingMoon11&&!environmentCaptureActive;
    const bool computedParticle=softParticle&&particleFlow11.ready();
    context->VSSetShader(computedParticle?particleFlow11.vertexShader():dx11.vertexShader.Get(),nullptr,0);
    ID3D11ShaderResourceView* particleOffsets=computedParticle?particleFlow11.offsets():nullptr;
    context->VSSetShaderResources(11,1,&particleOffsets);
    context->PSSetShader(drawingMoon11?dx11.moonCaster.Get():softParticle?dx11.softParticlePixel.Get():dx11.pixelShader.Get(),nullptr,0);
    if(softParticle) {
        context->UpdateSubresource(dx11.softParticleConstants.Get(),0,nullptr,softParticleData11.data(),0,0);
        context->PSSetConstantBuffers(4,1,dx11.softParticleConstants.GetAddressOf());
        context->VSSetConstantBuffers(4,1,dx11.softParticleConstants.GetAddressOf());
        context->PSSetShaderResources(10,1,dx11.depthView.GetAddressOf());
    } else {ID3D11ShaderResourceView* empty=nullptr;context->PSSetShaderResources(10,1,&empty);}
    context->VSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
    context->PSSetConstantBuffers(0,1,dx11.material.GetAddressOf());
    context->PSSetConstantBuffers(1,1,dx11.localLights.GetAddressOf());
    context->PSSetConstantBuffers(2,1,dx11.moonConstants.GetAddressOf());
    ID3D11ShaderResourceView* moonDepth=!drawingMoon11&&surface&&!environmentCaptureActive?dx11.moonView.Get():nullptr;
    context->PSSetShaderResources(2,1,&moonDepth);
    ID3D11ShaderResourceView* actorDepth=!drawingMoon11&&surface&&!environmentCaptureActive?
        dx11.actorShadowView.Get():nullptr;
    context->PSSetShaderResources(6,1,&actorDepth);
    const bool rayShadows=rayShadowFrame11&&draw.ultraMaterial[0]>.5f&&
        !drawingMoon11&&!environmentCaptureActive&&!softParticle&&!inspectionRendering11&&surface;
    ID3D11ShaderResourceView* rayViews[2]={
        rayShadows?rayShadowNodes11.Get():nullptr,rayShadows?rayShadowTriangles11.Get():nullptr};
    ID3D11Buffer* rayConstants=rayShadows?rayShadowConstants11.Get():nullptr;
    context->PSSetShaderResources(17,2,rayViews);
    context->PSSetConstantBuffers(7,1,&rayConstants);
    const bool actorRays=actorRayShadow11.active&&draw.ultraMaterial[0]>.5f&&
        !drawingMoon11&&!environmentCaptureActive&&!softParticle&&!inspectionRendering11&&surface;
    ID3D11ShaderResourceView* actorRayViews[2]={
        actorRays?actorRayShadow11.nodeView.Get():nullptr,actorRays?actorRayShadow11.triangleView.Get():nullptr};
    ID3D11Buffer* actorRayConstants=actorRays?actorRayShadow11.constants.Get():nullptr;
    context->PSSetShaderResources(19,2,actorRayViews);
    context->PSSetConstantBuffers(8,1,&actorRayConstants);
}

void submit11(D3DPRIMITIVETYPE topology,const std::vector<Vertex>& vertices11) {
    if(vertices11.empty()||vertices11.size()>UINT_MAX/sizeof(Vertex))return;
    D3D11_PRIMITIVE_TOPOLOGY native;
    switch(topology) {
    case D3DPT_TRIANGLELIST:native=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;break;
    case D3DPT_TRIANGLESTRIP:native=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;break;
    case D3DPT_LINELIST:native=D3D11_PRIMITIVE_TOPOLOGY_LINELIST;break;
    case D3DPT_LINESTRIP:native=D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;break;
    case D3DPT_POINTLIST:native=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;break;
    default:return;
    }
    applyState11();
    UINT offset=0;
    check(dx11.uploadGeometryVertices(vertices11.data(),UINT(vertices11.size()*sizeof(Vertex)),offset),"Direct3D 11 geometry upload");
    const UINT stride=sizeof(Vertex);
    dx11.context->IASetVertexBuffers(0,1,dx11.geometryVertices.GetAddressOf(),&stride,&offset);
    const auto primitive=tessellationTopology11(native);
    dx11.context->IASetPrimitiveTopology(primitive);
    timedGeometry11(primitive,UINT(vertices11.size()),[&]{dx11.context->Draw(UINT(vertices11.size()),0);});
    if(!drawingMoon11&&!environmentCaptureActive&&enabled(GL_DEPTH_TEST)) {
        ++dx11.frameSceneDraws;
        if(topology==D3DPT_TRIANGLELIST)dx11.frameSceneTriangles+=vertices11.size()/3;
        else if(topology==D3DPT_TRIANGLESTRIP&&vertices11.size()>2)dx11.frameSceneTriangles+=vertices11.size()-2;
    }
}

void submitIndexed11(const std::vector<Vertex>& vertices11,const std::vector<uint32_t>& indices11) {
    if(vertices11.empty()||indices11.size()<3||!ready11())return;
    if(vertices11.size()>UINT_MAX/sizeof(Vertex)||indices11.size()>UINT_MAX/sizeof(uint32_t))return;
    applyState11();
    UINT vertexOffset=0,indexOffset=0;
    check(dx11.uploadGeometryVertices(vertices11.data(),UINT(vertices11.size()*sizeof(Vertex)),vertexOffset),"Direct3D 11 geometry upload");
    check(dx11.uploadGeometryIndices(indices11.data(),UINT(indices11.size()*sizeof(uint32_t)),indexOffset),"Direct3D 11 index upload");
    const UINT stride=sizeof(Vertex);
    dx11.context->IASetVertexBuffers(0,1,dx11.geometryVertices.GetAddressOf(),&stride,&vertexOffset);
    dx11.context->IASetIndexBuffer(dx11.geometryIndices.Get(),DXGI_FORMAT_R32_UINT,indexOffset);
    const auto primitive=tessellationTopology11(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dx11.context->IASetPrimitiveTopology(primitive);
    timedGeometry11(primitive,UINT(indices11.size()),[&]{dx11.context->DrawIndexed(UINT(indices11.size()),0,0);});
    if(!drawingMoon11&&!environmentCaptureActive&&enabled(GL_DEPTH_TEST)) {
        ++dx11.frameSceneDraws;dx11.frameSceneTriangles+=indices11.size()/3;
    }
}

void uploadTexture11(Dx11Texture& texture,int level,int x,int y,int w,int h,GLenum format,const void* pixels){
    const D3D11_BOX box{UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
    const GLenum destinationFormat=texture.format==DXGI_FORMAT_B8G8R8A8_UNORM?GL_BGRA_EXT:GL_RGBA;
    const size_t stride=textureRowBytes(w,format);
    if(pixels&&format==destinationFormat&&stride>=size_t(w)*4&&stride<=UINT_MAX) {
        dx11.context->UpdateSubresource(texture.resource.Get(),UINT(level),&box,pixels,UINT(stride),0);
        return;
    }
    std::vector<uint8_t> converted(size_t(w)*size_t(h)*4);
    if(pixels)copyTextureRows(converted.data(),w*4,destinationFormat,pixels,format,w,h);
    dx11.context->UpdateSubresource(texture.resource.Get(),UINT(level),&box,converted.data(),UINT(w)*4,0);
}

void clear11(GLbitfield flags) {
    bindGeometryTargets11();
    const auto targets=geometryTargets11();
    auto* colorTarget=targets.color;
    auto* depthTarget=targets.depth;
    const bool colorBit=colorTarget&&(flags&GL_COLOR_BUFFER_BIT)!=0;
    const bool depthBit=depthTarget&&!softParticleFrame11&&(flags&GL_DEPTH_BUFFER_BIT)&&state.depthWrite;
    const bool stencilBit=depthTarget&&(flags&GL_STENCIL_BUFFER_BIT)&&(state.stencilWriteMask&255u);
    const bool fullColor=std::all_of(state.colorWrite.begin(),state.colorWrite.end(),[](bool v){return v;});
    if(!enabled(GL_SCISSOR_TEST)&&(!colorBit||fullColor)&&(!stencilBit||(state.stencilWriteMask&255u)==255u)){
        if(colorBit)dx11.context->ClearRenderTargetView(colorTarget,state.clear.data());
        const UINT clearDepth=(depthBit?D3D11_CLEAR_DEPTH:0)|(stencilBit?D3D11_CLEAR_STENCIL:0);
        if(clearDepth)dx11.context->ClearDepthStencilView(depthTarget,clearDepth,1.0f,BYTE(state.stencilClear));
        return;
    }
    if(!colorBit&&!depthBit&&!stencilBit)return;
    const State previous=state;
    auto* previousSurface=surface;
    const auto savedView=matrices[0].back(),savedProjection=matrices[1].back();
    surface=nullptr;
    state.enabled.clear();
    if(previous.enabled.count(GL_SCISSOR_TEST))state.enabled.insert(GL_SCISSOR_TEST);
    state.viewport={0,0,renderTargetWidth?renderTargetWidth:int(dx11.width),
            renderTargetHeight?renderTargetHeight:int(dx11.height)};
    if(!colorBit)state.colorWrite={false,false,false,false};
    if(depthBit){state.enabled.insert(GL_DEPTH_TEST);state.depthFunc=GL_ALWAYS;state.depthWrite=true;}
    if(stencilBit){
        state.enabled.insert(GL_STENCIL_TEST);state.stencilFunc=GL_ALWAYS;
        state.stencilDepthPass=GL_REPLACE;state.stencilReference=previous.stencilClear;
    }
    state.polygon=GL_FILL;
    matrices[0].back()=identity();matrices[1].back()=identity();
    std::vector<Vertex> triangle(3);
    triangle[0].x=-1;triangle[0].y=-1;triangle[1].x=-1;triangle[1].y=3;triangle[2].x=3;triangle[2].y=-1;
    const auto& c=state.clear;
    for(auto& v:triangle){v.z=1;v.color=color(c[0],c[1],c[2],c[3]);}
    submit11(D3DPT_TRIANGLELIST,triangle);
    matrices[0].back()=savedView;matrices[1].back()=savedProjection;
    state=previous;surface=previousSurface;
}


#ifndef NDEBUG
std::string verifyGeometry11() {
    const UINT size=32;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=size;
    desc.MipLevels=desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> pixels,depthPixels,staging;
    ComPtr<ID3D11RenderTargetView> colorTarget;
    ComPtr<ID3D11DepthStencilView> depthTarget;
    HRESULT result=dx11.device->CreateTexture2D(&desc,nullptr,pixels.GetAddressOf());
    if(FAILED(result))return "FAIL: geometry test color texture";
    result=dx11.device->CreateRenderTargetView(pixels.Get(),nullptr,colorTarget.GetAddressOf());
    if(FAILED(result))return "FAIL: geometry test color view";
    desc.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    result=dx11.device->CreateTexture2D(&desc,nullptr,depthPixels.GetAddressOf());
    if(FAILED(result))return "FAIL: geometry test depth texture";
    result=dx11.device->CreateDepthStencilView(depthPixels.Get(),nullptr,depthTarget.GetAddressOf());
    if(FAILED(result))return "FAIL: geometry test depth view";
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags=0;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    result=dx11.device->CreateTexture2D(&desc,nullptr,staging.GetAddressOf());
    if(FAILED(result))return "FAIL: geometry test staging texture";
    const auto oldColor=dx11.color;
    const auto oldDepth=dx11.depth;
    const State oldState=state;
    auto* oldSurface=surface;
    const bool oldInspection=inspectionRendering11,oldScene=inScene;
    const bool oldDirectGameplay=directGameplayRendering11;
    const int oldWidth=renderTargetWidth,oldHeight=renderTargetHeight;
    const auto oldView=matrices[0].back(),oldProjection=matrices[1].back();
    const auto oldConstants=constants;
    const auto oldSurfaceSettings=surfaceSettings11;
    const auto oldSurfaceKind=surfaceKind11;
    const bool oldSurfaceVcs=surfaceVcs11,oldSurfaceTexture=surfaceUsesTexture;
    const auto oldDualTexture=surfaceDualTexture,oldDetailTexture=detailTexture11;
    dx11.color=colorTarget;
    dx11.depth=depthTarget;
    renderTargetWidth=renderTargetHeight=int(size);
    inScene=true;
    surface=nullptr;
    state={};
    state.viewport={0,0,int(size),int(size)};
    state.enabled.insert(GL_DEPTH_TEST);
    state.depthFunc=GL_LESS;
    state.depthWrite=true;
    matrices[0].back()=identity();
    matrices[0].back()[14]=-3.f;
    const float nearPlane=.1f,farPlane=100.f;
    matrices[1].back()={1,0,0,0,0,1,0,0,0,0,
        -(farPlane+nearPlane)/(farPlane-nearPlane),-1,0,0,
        -2.f*farPlane*nearPlane/(farPlane-nearPlane),0};
    std::string status;
    try {
        Shader gameplaySurface{};
        constants={};
        constants[44]=100.f;constants[45]=200.f;constants[48]=1.f;
        surfaceKind11=eShaderKind::World;
        surfaceVcs11=false;surfaceUsesTexture=false;
        surfaceDualTexture=detailTexture11=0;
        const auto boundPixelShader=[&](ID3D11PixelShader* expected) {
            ComPtr<ID3D11PixelShader> actual;
            dx11.context->PSGetShader(actual.GetAddressOf(),nullptr,nullptr);
            return actual.Get()==expected;
        };
        const auto readCenter=[&](std::array<uint8_t,4>& value) {
            dx11.context->OMSetRenderTargets(0,nullptr,nullptr);
            dx11.context->CopyResource(staging.Get(),pixels.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT hr=dx11.context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped);
            if(FAILED(hr))return false;
            const auto* sample=static_cast<const uint8_t*>(mapped.pData)+
                size_t(size/2)*mapped.RowPitch+size_t(size/2)*4;
            std::copy_n(sample,value.size(),value.begin());
            dx11.context->Unmap(staging.Get(),0);
            return true;
        };
        const auto verify=[&](bool inspection,bool directGameplay,bool selectSurface) {
            inspectionRendering11=inspection;
            directGameplayRendering11=directGameplay;
            surface=selectSurface?&gameplaySurface:nullptr;
            surfaceSettings11=selectSurface?Float4{3.f,0,0,0}:Float4{};
            if(selectSurface) {
                // # Degenerate cutscene fog must not replace the opaque world with fog colour.
                constants[40]=1.f;constants[41]=1.f;constants[42]=0.f;
                constants[44]=constants[45]=1.f;
            }
            state.enabled.erase(GL_FOG);
            state.enabled.erase(GL_BLEND);
            state.depthWrite=true;
            if(!inspection&&!directGameplay) {
                state.enabled.insert(GL_FOG);
                state.fogStart=100.f;
                state.fogEnd=200.f;
            }
            const float black[4]={0,0,0,1};
            dx11.context->ClearRenderTargetView(colorTarget.Get(),black);
            dx11.context->ClearDepthStencilView(depthTarget.Get(),D3D11_CLEAR_DEPTH,1.f,0);
            std::vector<Vertex> triangle(3);
            triangle[0].x=-2;triangle[0].y=-2;
            triangle[1].x=2;triangle[1].y=-2;
            triangle[2].x=0;triangle[2].y=2;
            for(auto& vertex:triangle)vertex.color=color(1,0,0,1);
            const std::vector<uint32_t> indices{0,1,2};
            submitIndexed11(triangle,indices);
            if(!boundPixelShader(selectSurface||(!inspection&&!directGameplay)?
                    dx11.pixelShader.Get():dx11.inspectionPixelShader.Get()))return false;
            for(auto& vertex:triangle) {
                vertex.z=-1.f;
                vertex.color=color(0,1,0,1);
            }
            submit11(D3DPT_TRIANGLELIST,triangle);
            std::array<uint8_t,4> sample{};
            if(!readCenter(sample)||sample[0]<240||sample[1]>10||sample[2]>10)return false;
            // # A translucent overlay belongs in front of opaque geometry without writing depth.
            state.enabled.insert(GL_BLEND);
            state.src=GL_SRC_ALPHA;state.dst=GL_ONE_MINUS_SRC_ALPHA;
            state.depthWrite=false;
            for(auto& vertex:triangle) {
                vertex.z=.5f;vertex.color=color(0,0,1,.5f);
            }
            submit11(D3DPT_TRIANGLELIST,triangle);
            if(!readCenter(sample)||sample[0]<116||sample[0]>140||sample[1]>10||
                sample[2]<116||sample[2]>140)return false;
            // # Subsequent opaque geometry must restore blend/depth and ignore the overlay depth.
            state.enabled.erase(GL_BLEND);
            state.depthWrite=true;
            for(auto& vertex:triangle) {
                vertex.z=.25f;vertex.color=color(0,1,0,1);
            }
            submit11(D3DPT_TRIANGLELIST,triangle);
            return readCenter(sample)&&sample[0]<=10&&sample[1]>=240&&sample[2]<=10;
        };
        const bool inspectionPass=verify(true,false,false);
        const bool materialPass=verify(false,false,false);
        const bool advancedPass=verify(false,false,true);
        const bool gameplayPass=verify(false,true,true);
        const bool directFixedPass=verify(false,true,false);
        Shader vcsPsp{},ps2{},neo{};
        neo.neo=true;
        vcsPsp.psp=true;ps2.ps2=true;
        const auto consoleBinding=[&](Shader& shader,Dx11Program& program) {
            if(!program.pixel||!program.vertex||!program.constants||!program.layout)return false;
            surface=&shader;
            applyState11();
            return boundPixelShader(program.pixel.Get());
        };
        const bool consolePass=consoleBinding(vcsPsp,dx11.vcsPsp)&&
            consoleBinding(ps2,dx11.ps2)&&consoleBinding(neo,dx11.neo);
        status=std::string("Perspective, indexed drawing, fog, blend and depth readback: inspection ")+
            (inspectionPass?"PASS":"FAIL")+", material "+(materialPass?"PASS":"FAIL")+
            ", Aero High advanced "+(advancedPass?"PASS":"FAIL")+
            ", Aero High direct "+(gameplayPass?"PASS":"FAIL")+
            ", direct fixed-function "+(directFixedPass?"PASS":"FAIL")+
            ", direct console bindings "+(consolePass?"PASS":"FAIL");
    } catch(const std::exception& error) {
        status=std::string("FAIL: geometry test: ")+error.what();
    } catch(...) {
        status="FAIL: geometry test exception";
    }
    dx11.color=oldColor;
    dx11.depth=oldDepth;
    state=oldState;
    surface=oldSurface;
    inspectionRendering11=oldInspection;
    directGameplayRendering11=oldDirectGameplay;
    inScene=oldScene;
    renderTargetWidth=oldWidth;
    renderTargetHeight=oldHeight;
    matrices[0].back()=oldView;
    matrices[1].back()=oldProjection;
    constants=oldConstants;
    surfaceSettings11=oldSurfaceSettings;
    surfaceKind11=oldSurfaceKind;
    surfaceVcs11=oldSurfaceVcs;surfaceUsesTexture=oldSurfaceTexture;
    surfaceDualTexture=oldDualTexture;detailTexture11=oldDetailTexture;
    // # This is a startup-only test: leave no temporary shader, resource or viewport bound.
    dx11.context->ClearState();
    dx11.bindMain();
    dx11.finishGeometryFrame();
    dx11.lastSceneDraws=dx11.lastSceneTriangles=dx11.lastUploadBytes=0;
    return status;
}
#endif
