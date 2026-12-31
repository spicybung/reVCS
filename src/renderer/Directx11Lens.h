// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

void drawLens11(const CScreenDroplets& simulation,const RgbaImage* atlas) {
    if(environmentCaptureActive||!ready11())return;
    const D3D11_VIEWPORT viewport=viewport11();
    auto vertices=LensVertices(simulation,int(viewport.Width),int(viewport.Height),true);
    if(vertices.empty())return;
    auto* device=dx11.device.Get();
    auto* context=dx11.context.Get();
    if(!dx11.lens.vertex) {
        using namespace D3d11Bytecode;
        Dx11Program lens;
        check(device->CreateVertexShader(VSLens.data(),VSLens.size(),nullptr,lens.vertex.GetAddressOf()),"Lens VS");
        check(device->CreatePixelShader(PSLens.data(),PSLens.size(),nullptr,lens.pixel.GetAddressOf()),"Lens PS");
        const auto elements = Dx11Layouts::view(Dx11Layouts::lens);
        check(device->CreateInputLayout(elements.elements,elements.count,VSLens.data(),VSLens.size(),dx11.lensLayout.ReleaseAndGetAddressOf()),"Lens input");
        D3D11_BUFFER_DESC cb{};cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.ByteWidth=32;
        check(device->CreateBuffer(&cb,nullptr,lens.constants.GetAddressOf()),"Lens constants");
        D3D11_BLEND_DESC blend{};auto& rt=blend.RenderTarget[0];
        rt.BlendEnable=TRUE;rt.SrcBlend=D3D11_BLEND_SRC_ALPHA;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlendAlpha=D3D11_BLEND_ZERO;
        rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
        check(device->CreateBlendState(&blend,dx11.lensBlend.ReleaseAndGetAddressOf()),"Lens blend");
        dx11.lens=std::move(lens);
    }
    const bool hasAtlas=atlas&&atlas->width==256&&atlas->height==256&&atlas->rgba.size()==256u*256u*4u;
    if(hasAtlas&&(!dx11.lensAtlas.view||dx11.lensPixels!=atlas->rgba.data())) {
        if(!dx11.lensAtlas.view)check(dx11.texture(dx11.lensAtlas,256,256,1),"Lens height atlas");
        context->UpdateSubresource(dx11.lensAtlas.resource.Get(),0,nullptr,atlas->rgba.data(),256u*4u,0);
        dx11.lensPixels=atlas->rgba.data();
    }
    for(auto& vertex:vertices){
        const float x=vertex.position[0],y=vertex.position[1];
        vertex.position={2.f*x/viewport.Width-1.f,1.f-2.f*y/viewport.Height};
        vertex.scene={(x+viewport.TopLeftX)/dx11.width,(y+viewport.TopLeftY)/dx11.height};
    }
    const UINT bytes=UINT(vertices.size()*sizeof(CLensVertex));
    if(!dx11.lensVertexBuffer||bytes>dx11.lensBufferSize){
        D3D11_BUFFER_DESC vb{};vb.ByteWidth=std::max(16384u,bytes);vb.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        vb.Usage=D3D11_USAGE_DYNAMIC;vb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        check(device->CreateBuffer(&vb,nullptr,dx11.lensVertexBuffer.ReleaseAndGetAddressOf()),"Lens vertices");
        dx11.lensBufferSize=vb.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context->Map(dx11.lensVertexBuffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Map lens vertices");
    std::memcpy(mapped.pData,vertices.data(),bytes);context->Unmap(dx11.lensVertexBuffer.Get(),0);
    Dx11VolumeDetail::SavedState previous(context);
    Microsoft::WRL::ComPtr<ID3D11Buffer> oldVertices;UINT oldStride=0,oldOffset=0;
    context->IAGetVertexBuffers(0,1,oldVertices.GetAddressOf(),&oldStride,&oldOffset);
    copyFrame11(dx11.sceneCopy);
    const float width=float(dx11.width),height=float(dx11.height);
    struct { Float4 uv; int useAtlas; int pad[3]; } constants{{(viewport.TopLeftX+.5f)/width,
        (viewport.TopLeftY+.5f)/height,(viewport.TopLeftX+viewport.Width-.5f)/width,
        (viewport.TopLeftY+viewport.Height-.5f)/height},hasAtlas?1:0,{}};
    context->UpdateSubresource(dx11.lens.constants.Get(),0,nullptr,&constants,0,0);
    context->OMSetRenderTargets(1,dx11.color.GetAddressOf(),nullptr);
    context->OMSetBlendState(dx11.lensBlend.Get(),nullptr,UINT_MAX);
    context->RSSetState(dx11.fullscreenRaster.Get());context->RSSetViewports(1,&viewport);
    context->IASetInputLayout(dx11.lensLayout.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride=sizeof(CLensVertex),offset=0;
    context->IASetVertexBuffers(0,1,dx11.lensVertexBuffer.GetAddressOf(),&stride,&offset);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    context->VSSetShader(dx11.lens.vertex.Get(),nullptr,0);context->PSSetShader(dx11.lens.pixel.Get(),nullptr,0);
    context->PSSetConstantBuffers(0,1,dx11.lens.constants.GetAddressOf());
    context->PSSetSamplers(0,1,dx11.linearClamp.GetAddressOf());
    ID3D11ShaderResourceView* textures[]={hasAtlas?dx11.lensAtlas.view.Get():nullptr,dx11.sceneCopy.view.Get()};
    context->PSSetShaderResources(0,2,textures);context->Draw(UINT(vertices.size()),0);
    context->IASetVertexBuffers(0,1,oldVertices.GetAddressOf(),&oldStride,&oldOffset);
}
