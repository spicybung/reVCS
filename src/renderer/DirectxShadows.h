// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

namespace VcsDx {
namespace {
void releaseShadowTarget9(ShadowTarget9& target) {
    release(target.depth);release(target.color);release(target.texture);target.size=0;
}
void releaseAeroShadows9() {
    if(device){device->SetTexture(2,nullptr);device->SetTexture(6,nullptr);}
    releaseShadowTarget9(worldShadow9);releaseShadowTarget9(actorShadow9);
    release(shadowPreviousColor9);release(shadowPreviousDepth9);
}
void uploadAeroShadows() {
    if(dx11.context&&dx11.moonConstants)
        dx11.context->UpdateSubresource(dx11.moonConstants.Get(),0,nullptr,&shadowData11,0,0);
}
void bindAeroShadows9() {
    device->SetVertexShaderConstantF(40,shadowData11.cascades[0].data(),18);
    device->SetPixelShaderConstantF(40,shadowData11.cascades[0].data(),18);
    for(const auto& binding:{std::pair<DWORD,IDirect3DTexture9*>{2,worldShadow9.texture},
        std::pair<DWORD,IDirect3DTexture9*>{6,actorShadow9.texture}}) {
        device->SetTexture(binding.first,binding.second);
        device->SetSamplerState(binding.first,D3DSAMP_MINFILTER,D3DTEXF_POINT);
        device->SetSamplerState(binding.first,D3DSAMP_MAGFILTER,D3DTEXF_POINT);
        device->SetSamplerState(binding.first,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        device->SetSamplerState(binding.first,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
        device->SetSamplerState(binding.first,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    }
}
bool createShadowTarget9(ShadowTarget9& target,unsigned size) {
    if(target.texture&&target.size==size)return true;
    releaseShadowTarget9(target);
    HRESULT hr=device->CreateTexture(size,size,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,
        D3DPOOL_DEFAULT,&target.texture,nullptr);
    if(SUCCEEDED(hr))hr=target.texture->GetSurfaceLevel(0,&target.color);
    if(SUCCEEDED(hr))hr=device->CreateDepthStencilSurface(size,size,D3DFMT_D24S8,
        D3DMULTISAMPLE_NONE,0,TRUE,&target.depth,nullptr);
    if(FAILED(hr)){releaseShadowTarget9(target);return false;}
    target.size=size;return true;
}
bool compileShadowCaster9() {
    if(shadowCaster9.attempted)return shadowCaster9.vertex&&shadowCaster9.pixel;
    shadowCaster9.attempted=true;
    static constexpr char source[]=R"HLSL(
row_major float4x4 modelViewProjection:register(c4);
float4 frameParameters:register(c11);
sampler2D diffuseMap:register(s0);
struct Input {float3 position:POSITION;float3 normal:NORMAL;float4 color:COLOR0;float2 uv:TEXCOORD0;};
struct Output {float4 position:POSITION;float4 color:COLOR0;float2 uv:TEXCOORD0;float2 depth:TEXCOORD1;};
Output VSMain(Input v) {
 Output o;o.position=mul(float4(v.position,1),modelViewProjection);
 o.color=v.color;o.uv=v.uv;o.depth=o.position.zw;return o;
}
float4 PSMain(Output p):COLOR0 {
 float alpha=p.color.a;if(frameParameters.z>.5)alpha*=tex2D(diffuseMap,p.uv).a;
 if(alpha<=.5)discard;
 float depth=min(p.depth.x/p.depth.y,.999999);
 float3 encoded=frac(depth*float3(1,255,65025));
 encoded-=encoded.yzz*float3(1.0/255,1.0/255,0);
 return float4(encoded,1);
}
)HLSL";
    ID3DBlob* vertex=nullptr;ID3DBlob* pixel=nullptr;ID3DBlob* errors=nullptr;
    HRESULT hr=VcsD3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"VSMain","vs_3_0",
        D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vertex,&errors);
    release(errors);
    if(SUCCEEDED(hr))hr=VcsD3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"PSMain","ps_3_0",
        D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&pixel,&errors);
    if(FAILED(hr))diagnostic=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):
        "Could not compile the Direct3D 9 shadow caster.";
    release(errors);
    if(SUCCEEDED(hr))hr=device->CreateVertexShader(static_cast<const DWORD*>(vertex->GetBufferPointer()),&shadowCaster9.vertex);
    if(SUCCEEDED(hr))hr=device->CreatePixelShader(static_cast<const DWORD*>(pixel->GetBufferPointer()),&shadowCaster9.pixel);
    release(vertex);release(pixel);
    if(FAILED(hr)){release(shadowCaster9.vertex);release(shadowCaster9.pixel);return false;}
    return true;
}
bool beginAeroShadowFrame(const CAeroMoonShadowFrame& frame,unsigned size,unsigned cascade,bool actor) {
    if(aeroShadowDrawing||environmentCaptureActive||frame.depthHalfExtent<=0||!ready())return false;
    const unsigned tile=actor?size:size/2;
    if(dx11.device) {
        ID3D11ShaderResourceView* empty=nullptr;
        dx11.context->PSSetShaderResources(2,1,&empty);dx11.context->PSSetShaderResources(6,1,&empty);
        auto& depth=actor?dx11.actorShadowDepth:dx11.moonDepth;
        shadowDrawDepth11=depth.Get();
        dx11.context->OMSetRenderTargets(0,nullptr,shadowDrawDepth11);
        if(actor||cascade==0)dx11.context->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,1,0);
    } else {
        auto& target=actor?actorShadow9:worldShadow9;
        device->SetTexture(2,nullptr);device->SetTexture(6,nullptr);
        HRESULT setup=device->GetRenderTarget(0,&shadowPreviousColor9);
        if(SUCCEEDED(setup))setup=device->GetDepthStencilSurface(&shadowPreviousDepth9);
        if(SUCCEEDED(setup))setup=device->GetViewport(&shadowPreviousViewport9);
        if(FAILED(setup)) {
            release(shadowPreviousColor9);release(shadowPreviousDepth9);return false;
        }
        setup=device->SetRenderTarget(0,target.color);
        if(SUCCEEDED(setup))setup=device->SetDepthStencilSurface(target.depth);
        if(FAILED(setup)) {
            device->SetRenderTarget(0,shadowPreviousColor9);
            device->SetDepthStencilSurface(shadowPreviousDepth9);
            device->SetViewport(&shadowPreviousViewport9);
            release(shadowPreviousColor9);release(shadowPreviousDepth9);return false;
        }
        if(actor||cascade==0) {
            const D3DVIEWPORT9 full{0,0,size,size,0,1};device->SetViewport(&full);
            device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xffffffff,1,0);
        }
    }
    beforeMoonState11=state;beforeMoonSurface11=surface;
    shadowPreviousTexture=surfaceUsesTexture;shadowPreviousDualTexture=surfaceDualTexture;
    matrices[0].push_back(frame.view);matrices[1].push_back(frame.projection);
    state={};state.matrixMode=GL_MODELVIEW;
    state.viewport={int(actor?0:cascade%2*tile),int(actor?0:size-(cascade/2+1)*tile),int(tile),int(tile)};
    state.enabled={GL_DEPTH_TEST,GL_POLYGON_OFFSET_FILL};state.depthFunc=GL_LESS;state.depthWrite=true;
    if(actor) {
        state.enabled.insert(GL_ALPHA_TEST);
        state.alphaFunc=GL_GREATER;
        state.alphaRef=.5f;
    }
    state.offsetFactor=.5f;state.offset=1.0f;
    state.colorWrite={ !dx11.device,!dx11.device,!dx11.device,!dx11.device };
    renderTargetWidth=renderTargetHeight=int(size);
    surface=dx11.device?nullptr:&shadowCaster9;surfaceUsesTexture=true;surfaceDualTexture=0;
    aeroShadowDrawing=true;drawingMoon11=bool(dx11.device);
    return true;
}
}

void resetAeroShadows() {
    shadowFrames={};shadowData11={};uploadAeroShadows();
}
bool prepareAeroShadows(const CAeroCascades& cascades,const CAeroNightLight& moon,unsigned size) {
    if(!cascades.valid||size<32||environmentCaptureActive||!ready())return false;
    if(dx11.device) {
        size=std::min(size,unsigned(D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
        if(!dx11.moonDepth||dx11.moonSize!=size) {
            ComPtr<ID3D11ShaderResourceView> view;ComPtr<ID3D11DepthStencilView> depth;
            if(FAILED(dx11.createDepth(size,size,depth,&view)))return false;
            dx11.moonDepth=std::move(depth);dx11.moonView=std::move(view);dx11.moonSize=size;
        }
    } else {
        D3DCAPS9 caps{};if(FAILED(device->GetDeviceCaps(&caps)))return false;
        size=std::min(size,unsigned(std::min(caps.MaxTextureWidth,caps.MaxTextureHeight)));
        if(!createShadowTarget9(worldShadow9,size)||!compileShadowCaster9())return false;
    }
    shadowFrames=cascades;aeroShadowSize=size;
    shadowData11.cascades=cascades.eyeToLight;
    shadowData11.splits={cascades.splits[0],cascades.splits[1],cascades.splits[2],3};
    shadowData11.parameters={1.0f/size,moon.active?moon.shadowStrength:1.0f,0,0};
    shadowData11.filter={1.0f/size,shadowData11.parameters[1],0,0};
    shadowData11.eyeToLight=cascades.eyeToLight[2];
    const Matrix& camera=matrices[0].back();
    for(unsigned axis=0;axis<3;++axis) {
        shadowData11.direction[axis]=camera[axis]*moon.direction[0]+camera[axis+4]*moon.direction[1]+camera[axis+8]*moon.direction[2];
        shadowData11.strength[axis]=moon.direct[axis];shadowData11.ambient[axis]=moon.ambient[axis];
    }
    shadowData11.direction[3]=moon.active?1.f:2.f;
    uploadAeroShadows();return true;
}
bool beginAeroCascade(unsigned cascade) {
    return shadowFrames.valid&&cascade<3&&beginAeroShadowFrame(shadowFrames.frames[cascade],aeroShadowSize,cascade,false);
}
bool beginAeroActor(const CAeroMoonShadowFrame& frame,unsigned size,const std::array<float,3>* localLight) {
    if(frame.depthHalfExtent<=0||aeroShadowDrawing||size<64||size>1024||!ready())return false;
    if(dx11.device) {
        if(!dx11.actorShadowDepth||dx11.actorShadowSize!=size) {
            ComPtr<ID3D11ShaderResourceView> view;ComPtr<ID3D11DepthStencilView> depth;
            if(FAILED(dx11.createDepth(size,size,depth,&view)))return false;
            dx11.actorShadowDepth=std::move(depth);dx11.actorShadowView=std::move(view);dx11.actorShadowSize=size;
        }
    } else if(!createShadowTarget9(actorShadow9,size)||!compileShadowCaster9())return false;
    Matrix inverse{};
    if(!UnderwaterInverseViewProjection(identity().data(),matrices[0].back().data(),inverse))return false;
    shadowData11.actor=multiply(multiply(frame.projection,frame.view),inverse);
    if(!shadowFrames.valid)shadowData11.parameters[1]=1.0f;
    shadowData11.parameters[2]=1.f/size;shadowData11.parameters[3]=localLight?0.f:1.f;
    shadowData11.actorLight=localLight?Float4{(*localLight)[0],(*localLight)[1],(*localLight)[2],1.f}:Float4{};
    uploadAeroShadows();
    if(beginAeroShadowFrame(frame,size,0,true))return true;
    shadowData11.parameters[3]=0;shadowData11.actorLight={};uploadAeroShadows();return false;
}
void endAeroShadow() {
    if(!aeroShadowDrawing)return;
    if(dx11.device)dx11.bindMain();
    else {
        device->SetRenderTarget(0,shadowPreviousColor9);device->SetDepthStencilSurface(shadowPreviousDepth9);
        device->SetViewport(&shadowPreviousViewport9);
        release(shadowPreviousColor9);release(shadowPreviousDepth9);
    }
    matrices[0].pop_back();matrices[1].pop_back();
    state=beforeMoonState11;surface=beforeMoonSurface11;
    surfaceUsesTexture=shadowPreviousTexture;surfaceDualTexture=shadowPreviousDualTexture;
    renderTargetWidth=renderTargetHeight=0;aeroShadowDrawing=false;drawingMoon11=false;shadowDrawDepth11=nullptr;
}
void clearAeroActor() {
    shadowData11.parameters[3]=0;shadowData11.actorLight={};uploadAeroShadows();
}
}
