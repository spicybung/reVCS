// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

struct Dx11FilterConstants {
    Float4 texel,transform,bounds,parameters,colorGain,lavaFog;
    Matrix waterInverseViewProjection;
    Float4 waterCamera,waterExtinction,sunDirection,sunRadiance,moonDirection,moonRadiance;
    std::array<Float4,16> waterRectangle,waterHeights;
};
static_assert(sizeof(Dx11FilterConstants)==48*16);

Dx11FilterConstants filterConstants11(float mode) {
    const auto v=viewport11();
    const float x=1.f/dx11.width,y=1.f/dx11.height;
    Dx11FilterConstants c{};
    c.texel={x,y,mode,0};
    c.transform={v.Width*x,v.Height*y,v.TopLeftX*x,v.TopLeftY*y};
    c.bounds={(v.TopLeftX+.5f)*x,(v.TopLeftY+.5f)*y,(v.TopLeftX+v.Width-.5f)*x,(v.TopLeftY+v.Height-.5f)*y};
    return c;
}

void copyFrame11(Dx11Texture& target) {
    D3D11_TEXTURE2D_DESC sourceDescription{};
    dx11.back->GetDesc(&sourceDescription);
    if(target.width!=dx11.width||target.height!=dx11.height||target.format!=sourceDescription.Format)
        check(dx11.texture(target,dx11.width,dx11.height,1,D3D11_BIND_SHADER_RESOURCE,
            sourceDescription.Format),"Direct3D 11 scene filter texture");
    ID3D11ShaderResourceView* none[2]{};
    dx11.context->PSSetShaderResources(0,2,none);
    dx11.context->OMSetRenderTargets(0,nullptr,nullptr);
    dx11.context->CopyResource(target.resource.Get(),dx11.back.Get());
}

ComPtr<ID3D11Texture2D> waterDepthTexture11;
ComPtr<ID3D11ShaderResourceView> waterDepthView11;

bool copyWaterDepth11() {
    if(!dx11.depth||!dx11.depthView)return false;
    ComPtr<ID3D11Resource> source;
    dx11.depth->GetResource(source.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if(FAILED(source.As(&texture)))return false;
    D3D11_TEXTURE2D_DESC description{};
    texture->GetDesc(&description);
    if(description.SampleDesc.Count!=1||description.ArraySize!=1)return false;
    D3D11_TEXTURE2D_DESC previous{};
    if(waterDepthTexture11)waterDepthTexture11->GetDesc(&previous);
    if(!waterDepthView11||description.Width!=previous.Width||description.Height!=previous.Height||
        description.Format!=previous.Format) {
        description.Usage=D3D11_USAGE_DEFAULT;
        description.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        description.CPUAccessFlags=0;
        description.MiscFlags=0;
        ComPtr<ID3D11Texture2D> replacement;
        ComPtr<ID3D11ShaderResourceView> view;
        D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
        dx11.depthView->GetDesc(&viewDescription);
        if(FAILED(dx11.device->CreateTexture2D(&description,nullptr,replacement.GetAddressOf()))||
            FAILED(dx11.device->CreateShaderResourceView(replacement.Get(),&viewDescription,view.GetAddressOf())))
            return false;
        waterDepthTexture11=std::move(replacement);
        waterDepthView11=std::move(view);
    }
    ID3D11ShaderResourceView* empty=nullptr;
    dx11.context->PSSetShaderResources(5,1,&empty);
    dx11.context->OMSetRenderTargets(0,nullptr,nullptr);
    dx11.context->CopyResource(waterDepthTexture11.Get(),source.Get());
    return true;
}

void filterDraw11(const Dx11FilterConstants& constants,const D3D11_VIEWPORT& viewport,
        ID3D11RenderTargetView* target,ID3D11ShaderResourceView* first,ID3D11ShaderResourceView* second,
        ID3D11DepthStencilView* depthStencil=nullptr) {
    auto* c=dx11.context.Get();
    auto& filter=dx11.sceneFilter;
    ID3D11ShaderResourceView* sources[]={first,second};
    ID3D11ShaderResourceView* none[2]{};
    c->PSSetShaderResources(0,2,none);
    c->OMSetRenderTargets(1,&target,depthStencil);
    c->OMSetBlendState(nullptr,nullptr,UINT_MAX);
    c->RSSetState(dx11.fullscreenRaster.Get());c->RSSetViewports(1,&viewport);
    c->IASetInputLayout(nullptr);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->GSSetShader(nullptr,nullptr,0);c->HSSetShader(nullptr,nullptr,0);c->DSSetShader(nullptr,nullptr,0);
    c->VSSetShader(filter.vertex.Get(),nullptr,0);c->PSSetShader(filter.pixel.Get(),nullptr,0);
    c->UpdateSubresource(filter.constants.Get(),0,nullptr,&constants,0,0);
    c->PSSetConstantBuffers(0,1,filter.constants.GetAddressOf());
    c->PSSetShaderResources(0,2,sources);c->PSSetSamplers(0,1,dx11.linearClamp.GetAddressOf());
    c->Draw(3,0);
}

void drawFrameBlur11(unsigned opacity) {
    if(!opacity||environmentCaptureActive||!ready11()){blurHistoryReady=false;return;}
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    if(dx11.previousFrame.width!=dx11.width||dx11.previousFrame.height!=dx11.height||
        dx11.previousBlurViewport!=state.viewport)blurHistoryReady=false;
    if(blurHistoryReady) {
        copyFrame11(dx11.sceneCopy);
        auto c=filterConstants11(1);
        c.texel[3]=float(std::min(255u,opacity))/255.f;
        filterDraw11(c,viewport11(),dx11.color.Get(),dx11.sceneCopy.view.Get(),dx11.previousFrame.view.Get());
    }
    copyFrame11(dx11.previousFrame);
    dx11.previousBlurViewport=state.viewport;blurHistoryReady=true;
}

void drawFxaa11() {
    if(environmentCaptureActive)return;
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    copyFrame11(dx11.sceneCopy);
    filterDraw11(filterConstants11(0),viewport11(),dx11.color.Get(),dx11.sceneCopy.view.Get(),nullptr);
}

void drawHeatHaze11(const CHeatHazeFrame& frame) {
    if(environmentCaptureActive||drawingMoon11||!(frame.strength>0)||!(frame.depthNumerator>0)||
        !ready11()||!dx11.depthView)return;
    const float plane=frame.depthBias-frame.depthNumerator/55.f;
    if(!(plane>0.f&&plane<1.f)||!dx11.waterReadDepth)return;
    const auto viewport=viewport11();
    auto c=filterConstants11(4);
    c.parameters={frame.strength,frame.seconds,frame.drift,frame.horizon};
    c.colorGain={frame.depthNumerator,frame.depthBias,frame.slope,viewport.Width/viewport.Height};
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    copyFrame11(dx11.sceneCopy);

    auto* context=dx11.context.Get();
    auto* depth=dx11.waterReadDepth.Get();
    auto maskViewport=viewport;
    maskViewport.MinDepth=plane;
    context->OMSetRenderTargets(0,nullptr,depth);
    context->OMSetDepthStencilState(dx11.heatMask.Get(),dx11.heatStencilBit);
    context->RSSetState(dx11.fullscreenRaster.Get());
    context->RSSetViewports(1,&maskViewport);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->GSSetShader(nullptr,nullptr,0);
    context->HSSetShader(nullptr,nullptr,0);
    context->DSSetShader(nullptr,nullptr,0);
    context->VSSetShader(dx11.sceneFilter.vertex.Get(),nullptr,0);
    context->PSSetShader(nullptr,nullptr,0);
    context->OMSetBlendState(nullptr,nullptr,UINT_MAX);
    context->Draw(3,0);

    // # Consume the bit on the same triangle without clearing other masks or adjacent viewports.
    context->OMSetDepthStencilState(dx11.heatComposite.Get(),dx11.heatStencilBit);
    filterDraw11(c,viewport,dx11.color.Get(),dx11.sceneCopy.view.Get(),dx11.depthView.Get(),depth);
}

void drawUnderwater11(const CUnderwaterFrame& s) {
    if(environmentCaptureActive)return;
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    copyFrame11(dx11.sceneCopy);
    const auto v=viewport11();
    auto c=filterConstants11(2);
    c.parameters={s.gameSeconds,std::clamp((s.immersion-.535f)/.465f,0.f,1.f),1.f/v.Width,
        std::max(.04f,1.f-s.cameraDepth/90.f)};
    c.colorGain={s.colorGain[0],s.colorGain[1],s.colorGain[2],1};
    c.lavaFog={s.fogColor[0],s.fogColor[1],s.fogColor[2],s.lava?.48f:0.f};
    if(s.highOptics&&!s.lava) {
        c.waterInverseViewProjection=s.inverseViewProjection;
        c.waterCamera={s.camera[0],s.camera[1],s.camera[2],1};
        c.waterExtinction={s.extinction[0],s.extinction[1],s.extinction[2],float(s.volumeCount)};
        c.sunDirection={s.sunDirection[0],s.sunDirection[1],s.sunDirection[2],s.halloweenSeabedGlow?1.f:0.f};
        c.sunRadiance={s.sunRadiance[0],s.sunRadiance[1],s.sunRadiance[2],0};
        c.moonDirection={s.moonDirection[0],s.moonDirection[1],s.moonDirection[2],0};
        c.moonRadiance={s.moonRadiance[0],s.moonRadiance[1],s.moonRadiance[2],0};
        for(unsigned index=0;index<std::min(s.volumeCount,unsigned(s.MaximumVolumes));++index) {
            const auto& volume=s.volumes[index];
            c.waterRectangle[index]={volume.west,volume.east,volume.south,volume.north};
            c.waterHeights[index]={volume.surface,volume.bottom,0,0};
        }
    }
    filterDraw11(c,v,dx11.color.Get(),dx11.sceneCopy.view.Get(),s.highOptics&&!s.lava?dx11.depthView.Get():nullptr);
}

void drawPs2Filters11(const CPs2PostEffects& settings) {
    if(environmentCaptureActive)return;
    Dx11VolumeDetail::SavedState previous(dx11.context.Get());
    const auto viewport=viewport11();
    auto c=filterConstants11(3);
    for(unsigned i=0;i<3;++i)c.colorGain[i]=float(settings.filter[i]);
    copyFrame11(dx11.sceneCopy);
    auto step=[&](unsigned target,ID3D11ShaderResourceView* source,const Float4& parameters){
        const UINT size=target==2?512:256;
        auto& texture=dx11.ps2Targets[target];
        auto& rtv=dx11.ps2Views[target];
        if(!rtv){
            check(dx11.texture(texture,size,size,1,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET),"Direct3D 11 PS2 filter texture");
            check(dx11.device->CreateRenderTargetView(texture.resource.Get(),nullptr,rtv.ReleaseAndGetAddressOf()),
                "Direct3D 11 PS2 filter render target");
        }
        const D3D11_VIEWPORT targetViewport{0,0,float(size),float(size),0,1};
        c.parameters=parameters;
        filterDraw11(c,targetViewport,rtv.Get(),source,dx11.sceneCopy.view.Get());
    };
    if(settings.radiosityIntensity){
        step(0,dx11.sceneCopy.view.Get(),{0,float(settings.radiosityThreshold),0,0});
        for(unsigned pass=0;pass<4;++pass)
            step(1-pass%2,dx11.ps2Targets[pass%2].view.Get(),{pass%2?2.f:1.f,0,0,0});
        c.parameters={3,float(settings.radiosityIntensity),0,0};
        filterDraw11(c,viewport,dx11.color.Get(),dx11.ps2Targets[0].view.Get(),dx11.sceneCopy.view.Get());
        copyFrame11(dx11.sceneCopy);
    }
    if(settings.glowMix||settings.filter[0]||settings.filter[1]||settings.filter[2]){
        step(2,dx11.sceneCopy.view.Get(),{6,0,0,0});
        const auto shift=settings.glowUvOffset(viewport.Width,viewport.Height);
        c.parameters={4,shift[0],shift[1],float(settings.glowMix)};
        filterDraw11(c,viewport,dx11.color.Get(),dx11.ps2Targets[2].view.Get(),dx11.sceneCopy.view.Get());
    }
}
