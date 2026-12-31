// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace Dx11VolumeDetail {
template<class T> inline void release(T*& value) {
    if(value)value->Release();
    value=nullptr;
}

// # All shader objects used by reVCS are statically linked. Only PS t0/t1/t2, PS s0 and PS b0 are changed by the two fullscreen passes.
struct SavedState {
    ID3D11DeviceContext* context;
    ID3D11RenderTargetView* targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* depthView=nullptr;
    ID3D11DepthStencilState* depthState=nullptr;
    ID3D11BlendState* blend=nullptr;
    ID3D11RasterizerState* raster=nullptr;
    ID3D11InputLayout* layout=nullptr;
    ID3D11VertexShader* vertex=nullptr;
    ID3D11PixelShader* pixel=nullptr;
    ID3D11GeometryShader* geometry=nullptr;
    ID3D11HullShader* hull=nullptr;
    ID3D11DomainShader* domain=nullptr;
    ID3D11Buffer* constants=nullptr;
    ID3D11ShaderResourceView* textures[3]{};
    ID3D11SamplerState* sampler=nullptr;
    D3D11_PRIMITIVE_TOPOLOGY topology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT viewportCount=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    UINT stencilReference=0,sampleMask=0;
    FLOAT blendFactor[4]{};

    explicit SavedState(ID3D11DeviceContext* native):context(native) {
        context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,targets,&depthView);
        context->OMGetDepthStencilState(&depthState,&stencilReference);
        context->OMGetBlendState(&blend,blendFactor,&sampleMask);
        context->RSGetState(&raster);
        context->RSGetViewports(&viewportCount,viewports);
        context->IAGetInputLayout(&layout);
        context->IAGetPrimitiveTopology(&topology);
        context->VSGetShader(&vertex,nullptr,nullptr);
        context->PSGetShader(&pixel,nullptr,nullptr);
        context->GSGetShader(&geometry,nullptr,nullptr);
        context->HSGetShader(&hull,nullptr,nullptr);
        context->DSGetShader(&domain,nullptr,nullptr);
        context->PSGetConstantBuffers(0,1,&constants);
        context->PSGetSamplers(0,1,&sampler);
        context->PSGetShaderResources(0,3,textures);
    }
    ~SavedState() {
        ID3D11ShaderResourceView* empty[3]{};
        context->PSSetShaderResources(0,3,empty);
        UINT targetCount=D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;
        while(targetCount&&!targets[targetCount-1])--targetCount;
        context->OMSetRenderTargets(targetCount,targets,depthView);
        context->OMSetDepthStencilState(depthState,stencilReference);
        context->OMSetBlendState(blend,blendFactor,sampleMask);
        context->RSSetState(raster);
        context->RSSetViewports(viewportCount,viewports);
        context->IASetInputLayout(layout);
        context->IASetPrimitiveTopology(topology);
        context->VSSetShader(vertex,nullptr,0);
        context->PSSetShader(pixel,nullptr,0);
        context->GSSetShader(geometry,nullptr,0);
        context->HSSetShader(hull,nullptr,0);
        context->DSSetShader(domain,nullptr,0);
        context->PSSetConstantBuffers(0,1,&constants);
        context->PSSetSamplers(0,1,&sampler);
        context->PSSetShaderResources(0,3,textures);
        for(auto*& texture:textures)release(texture);
        for(auto*& view:targets)release(view);
        release(depthView);release(depthState);release(blend);release(raster);release(layout);
        release(vertex);release(pixel);release(geometry);release(hull);release(domain);
        release(constants);release(sampler);
    }
};
}

inline void Dx11VolumePass::reset() {
    using Dx11VolumeDetail::release;
    release(target);release(scattering);release(pointClamp);release(additiveRgb);release(noDepth);release(raster);
    release(buffer);release(vertexShader);release(integrateShader);release(compositeShader);release(owner);
    reducedWidth=0;reducedHeight=0;
}

inline bool Dx11VolumePass::prepare(ID3D11Device* device,const Dx11VolumeShaders& shaders,
    unsigned width,unsigned height) {
    using Dx11VolumeDetail::release;
    if(owner!=device) {
        reset();
        if(!shaders.vertex.data||!shaders.vertex.size||!shaders.integrate.data||!shaders.integrate.size||
            !shaders.composite.data||!shaders.composite.size)return false;
        D3D11_BUFFER_DESC constants{};
        constants.ByteWidth=sizeof(Dx11VolumeConstants);
        constants.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        constants.Usage=D3D11_USAGE_DEFAULT;
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxAnisotropy=1;
        sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
        sampler.MaxLOD=D3D11_FLOAT32_MAX;
        D3D11_BLEND_DESC blend{};
        auto& attachment=blend.RenderTarget[0];
        attachment.BlendEnable=TRUE;
        attachment.SrcBlend=attachment.DestBlend=D3D11_BLEND_ONE;
        attachment.BlendOp=attachment.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        attachment.SrcBlendAlpha=D3D11_BLEND_ZERO;
        attachment.DestBlendAlpha=D3D11_BLEND_ONE;
        attachment.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable=FALSE;
        depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc=D3D11_COMPARISON_ALWAYS;
        depth.StencilReadMask=depth.StencilWriteMask=0xff;
        depth.FrontFace.StencilFailOp=depth.FrontFace.StencilDepthFailOp=depth.FrontFace.StencilPassOp=D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
        depth.BackFace=depth.FrontFace;
        D3D11_RASTERIZER_DESC rasterizer{};
        rasterizer.FillMode=D3D11_FILL_SOLID;
        rasterizer.CullMode=D3D11_CULL_NONE;
        rasterizer.DepthClipEnable=TRUE;
        if(FAILED(device->CreateVertexShader(shaders.vertex.data,shaders.vertex.size,nullptr,&vertexShader))||
            FAILED(device->CreatePixelShader(shaders.integrate.data,shaders.integrate.size,nullptr,&integrateShader))||
            FAILED(device->CreatePixelShader(shaders.composite.data,shaders.composite.size,nullptr,&compositeShader))||
            FAILED(device->CreateBuffer(&constants,nullptr,&buffer))||
            FAILED(device->CreateSamplerState(&sampler,&pointClamp))||
            FAILED(device->CreateBlendState(&blend,&additiveRgb))||
            FAILED(device->CreateDepthStencilState(&depth,&noDepth))||
            FAILED(device->CreateRasterizerState(&rasterizer,&raster))) {
            reset();return false;
        }
        owner=device;owner->AddRef();
    }
    if(target&&scattering&&width==reducedWidth&&height==reducedHeight)return true;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_DEFAULT;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* texture=nullptr;
    ID3D11RenderTargetView* nextTarget=nullptr;
    ID3D11ShaderResourceView* nextScattering=nullptr;
    const bool ready=SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&texture))&&
        SUCCEEDED(device->CreateRenderTargetView(texture,nullptr,&nextTarget))&&
        SUCCEEDED(device->CreateShaderResourceView(texture,nullptr,&nextScattering));
    release(texture);
    if(!ready){release(nextTarget);release(nextScattering);return false;}
    release(target);release(scattering);
    target=nextTarget;scattering=nextScattering;reducedWidth=width;reducedHeight=height;
    return true;
}

inline bool Dx11VolumePass::draw(ID3D11Device* device,ID3D11DeviceContext* context,
    ID3D11RenderTargetView* sceneColor,ID3D11ShaderResourceView* sceneDepth,const D3D11_VIEWPORT& viewport,
    const Dx11VolumeShaders& shaders,const CAeroLocalVolumeLight* sources,unsigned count,
    const float* projection,const float* view,const Dx11ShaftConstants* shafts,ID3D11ShaderResourceView* atlas) {
    if(!atlas)shafts=nullptr;
    if(!device||!context||!sceneColor||!sceneDepth||(count&&!sources)||(!count&&!shafts)||count>CAeroLocalVolumeSelection::Maximum||
        !std::isfinite(viewport.TopLeftX)||!std::isfinite(viewport.TopLeftY)||!std::isfinite(viewport.Width)||
        !std::isfinite(viewport.Height)||viewport.Width<=0||viewport.Height<=0||viewport.TopLeftX<0||
        viewport.TopLeftY<0||viewport.MinDepth!=0.0f||viewport.MaxDepth!=1.0f)return false;
    ID3D11Resource* depthResource=nullptr;
    sceneDepth->GetResource(&depthResource);
    if(!depthResource)return false;
    D3D11_RESOURCE_DIMENSION dimension{};
    depthResource->GetType(&dimension);
    D3D11_TEXTURE2D_DESC desc{};
    if(dimension==D3D11_RESOURCE_DIMENSION_TEXTURE2D)
        static_cast<ID3D11Texture2D*>(depthResource)->GetDesc(&desc);
    depthResource->Release();
    if(!desc.Width||!desc.Height||desc.SampleDesc.Count!=1||
        viewport.TopLeftX+viewport.Width>float(desc.Width)||viewport.TopLeftY+viewport.Height>float(desc.Height))
        return false;
    const unsigned width=(unsigned(std::ceil(viewport.Width))+3)/4,height=(unsigned(std::ceil(viewport.Height))+3)/4;
    Dx11VolumeConstants constants;
    if(!VcsDx11VolumeConstants(constants,sources,count,projection,view,width,height,
        {viewport.Width/desc.Width,viewport.Height/desc.Height,viewport.TopLeftX/desc.Width,viewport.TopLeftY/desc.Height},shafts)||
        !prepare(device,shaders,width,height))return false;
    Dx11VolumeDetail::SavedState previous(context);
    context->UpdateSubresource(buffer,0,nullptr,&constants,0,0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader,nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);
    context->HSSetShader(nullptr,nullptr,0);
    context->DSSetShader(nullptr,nullptr,0);
    context->RSSetState(raster);
    context->OMSetDepthStencilState(noDepth,0);
    context->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    context->OMSetRenderTargets(1,&target,nullptr);
    const D3D11_VIEWPORT reduced{0,0,float(width),float(height),0,1};
    context->RSSetViewports(1,&reduced);
    context->PSSetConstantBuffers(0,1,&buffer);
    context->PSSetSamplers(0,1,&pointClamp);
    context->PSSetShaderResources(0,1,&sceneDepth);
    if(shafts)context->PSSetShaderResources(2,1,&atlas);
    context->PSSetShader(integrateShader,nullptr,0);
    context->Draw(3,0);
    context->OMSetRenderTargets(1,&sceneColor,nullptr);
    context->RSSetViewports(1,&viewport);
    context->OMSetBlendState(additiveRgb,nullptr,0xffffffffu);
    context->PSSetShaderResources(1,1,&scattering);
    context->PSSetShader(compositeShader,nullptr,0);
    context->Draw(3,0);
    return true;
}
