// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Directx11VolumeConstants.h"
#include <d3d11.h>
#include <cstddef>

struct Dx11VolumeBytecode {
    const void* data=nullptr;
    size_t size=0;
};

struct Dx11VolumeShaders {
    Dx11VolumeBytecode vertex,integrate,composite;
};

class Dx11VolumePass {
public:
    Dx11VolumePass()=default;
    Dx11VolumePass(const Dx11VolumePass&)=delete;
    Dx11VolumePass& operator=(const Dx11VolumePass&)=delete;
    ~Dx11VolumePass(){reset();}
    void reset();
    bool draw(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11RenderTargetView* sceneColor,
        ID3D11ShaderResourceView* sceneDepth,const D3D11_VIEWPORT& viewport,
        const Dx11VolumeShaders& shaders,const CAeroLocalVolumeLight* sources,
        unsigned count,const float* projection,const float* view,
        const Dx11ShaftConstants* shafts=nullptr,ID3D11ShaderResourceView* atlas=nullptr);
private:
    ID3D11Device* owner=nullptr;
    ID3D11VertexShader* vertexShader=nullptr;
    ID3D11PixelShader* integrateShader=nullptr;
    ID3D11PixelShader* compositeShader=nullptr;
    ID3D11Buffer* buffer=nullptr;
    ID3D11SamplerState* pointClamp=nullptr;
    ID3D11BlendState* additiveRgb=nullptr;
    ID3D11DepthStencilState* noDepth=nullptr;
    ID3D11RasterizerState* raster=nullptr;
    ID3D11RenderTargetView* target=nullptr;
    ID3D11ShaderResourceView* scattering=nullptr;
    unsigned reducedWidth=0,reducedHeight=0;
    bool prepare(ID3D11Device* device,const Dx11VolumeShaders& shaders,unsigned width,unsigned height);
};

#include "Directx11VolumeData.h"
