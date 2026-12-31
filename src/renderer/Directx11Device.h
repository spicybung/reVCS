// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <d3d11.h>
#include <dxgi.h>
#include <d3d11sdklayers.h>
#include <cstdio>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>
#include "D3D11Bytecode.h"
#include "Directx11VertexLayouts.h"
#include "DX11StreamPlan.h"

namespace VcsDx {
using Microsoft::WRL::ComPtr;

struct Dx11Texture {
    ComPtr<ID3D11Texture2D> resource;
    ComPtr<ID3D11ShaderResourceView> view;
    UINT width=0, height=0, levels=0;
    DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM;
};

struct Dx11Program {
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11InputLayout> layout;
    const char* failedOperation = "";

    HRESULT create(ID3D11Device* device,const void* vs,size_t vsBytes,const void* ps,size_t psBytes,
        const D3D11_INPUT_ELEMENT_DESC* elements,UINT count,UINT constantBytes) {
        failedOperation = "CreateVertexShader";
        HRESULT hr = device->CreateVertexShader(vs, vsBytes, nullptr, vertex.GetAddressOf());
        if (FAILED(hr)) return hr;
        failedOperation = "CreatePixelShader";
        hr = device->CreatePixelShader(ps, psBytes, nullptr, pixel.GetAddressOf());
        if (FAILED(hr)) return hr;
        if (count) {
            failedOperation = "CreateInputLayout";
            hr = device->CreateInputLayout(elements, count, vs, vsBytes, layout.GetAddressOf());
            if (FAILED(hr)) return hr;
        }
        failedOperation = "CreateBuffer";
        if (!constantBytes || (constantBytes % 16) != 0 || constantBytes > 65536u)
            return E_INVALIDARG;
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = constantBytes;
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        hr = device->CreateBuffer(&buffer, nullptr, constants.GetAddressOf());
        if (SUCCEEDED(hr)) failedOperation = "";
        return hr;
    }
    void bind(ID3D11DeviceContext* context,const void* data) {
        context->UpdateSubresource(constants.Get(),0,nullptr,data,0,0);
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vertex.Get(),nullptr,0);
        context->PSSetShader(pixel.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    }
};

class Direct3D11Device {
public:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth,waterReadDepth;
    ComPtr<ID3D11ShaderResourceView> depthView,moonView;
    ComPtr<ID3D11DepthStencilView> moonDepth,actorShadowDepth;
    ComPtr<ID3D11ShaderResourceView> actorShadowView;
    UINT actorShadowSize=0;
    ComPtr<ID3D11PixelShader> moonCaster;
    ComPtr<ID3D11Buffer> moonConstants;
    UINT moonSize=0;
    ComPtr<ID3D11Texture2D> back;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader,inspectionPixelShader;
    ComPtr<ID3D11HullShader> tessellationHull;
    ComPtr<ID3D11DomainShader> tessellationDomain;
    ComPtr<ID3D11Buffer> tessellationConstants;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> material,stream,streamIndices,localLights;
    UINT width=0,height=0,streamBytes=0,streamIndexBytes=0,interval=1;
    ComPtr<ID3D11Buffer> geometryVertices,geometryIndices;
    UINT geometryVertexCapacity=0,geometryIndexCapacity=0;
    UINT geometryVertexCursor=0,geometryIndexCursor=0;
    std::uint64_t frameSceneDraws=0,frameSceneTriangles=0,frameUploadBytes=0;
    std::uint64_t lastSceneDraws=0,lastSceneTriangles=0,lastUploadBytes=0;

    void finishGeometryFrame() {
        lastSceneDraws=frameSceneDraws;lastSceneTriangles=frameSceneTriangles;
        lastUploadBytes=frameUploadBytes;
        frameSceneDraws=frameSceneTriangles=frameUploadBytes=0;
        geometryVertexCursor=geometryIndexCursor=0;
    }
    std::string adapter;
    std::string initializationStage;
    std::string initializationAttempts;
    std::string optionalWarnings;
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;

    static std::string resultText(HRESULT result) {
        char value[16]{};
        std::snprintf(value, sizeof(value), "0x%08lX", static_cast<unsigned long>(result));
        return value;
    }

    static std::string adapterName(const wchar_t* description) {
        char name[512]{};
        WideCharToMultiByte(CP_UTF8, 0, description, -1, name, sizeof(name), nullptr, nullptr);
        return name;
    }

    void addAttempt(const std::string& operation, HRESULT result) {
        if (!initializationAttempts.empty()) initializationAttempts += "; ";
        initializationAttempts += operation + " " + resultText(result);
    }

    std::string debugMessages() const {
        ComPtr<ID3D11InfoQueue> queue;
        if (!device || FAILED(device.As(&queue))) return {};
        std::string messages;
        const UINT64 count = queue->GetNumStoredMessagesAllowedByRetrievalFilter();
        for (UINT64 i = count > 12 ? count - 12 : 0; i < count; ++i) {
            SIZE_T bytes = 0;
            if (FAILED(queue->GetMessage(i, nullptr, &bytes)) || !bytes || bytes > 65536)
                continue;
            std::vector<uint8_t> buffer(bytes);
            auto* message = reinterpret_cast<D3D11_MESSAGE*>(buffer.data());
            if (FAILED(queue->GetMessage(i, message, &bytes))) continue;
            if (message->Severity > D3D11_MESSAGE_SEVERITY_WARNING || !message->pDescription)
                continue;
            if (!messages.empty()) messages += " | ";
            messages += message->pDescription;
        }
        return messages;
    }

    std::string startupFailure(HRESULT result) const {
        std::string message = initializationStage + " failed (" + resultText(result) + ")";
        if (!adapter.empty()) message += " on " + adapter;
        if (!initializationAttempts.empty()) message += ". Attempts: " + initializationAttempts;
        const auto debug = debugMessages();
        if (!debug.empty()) message += ". D3D11: " + debug;
        return message;
    }

    bool tessellationAvailable() const {
        return tessellationHull && tessellationDomain && tessellationConstants;
    }

    HRESULT createHardwareDevice(IDXGIAdapter* candidate, UINT flags) {
        const D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0
        };
        const auto driverType = candidate ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
        auto attempt = [&](const D3D_FEATURE_LEVEL* requested, UINT count, UINT creationFlags) {
            device.Reset();
            context.Reset();
            return D3D11CreateDevice(candidate, driverType, nullptr, creationFlags,
                requested, count, D3D11_SDK_VERSION, device.GetAddressOf(),
                &featureLevel, context.GetAddressOf());
        };
        HRESULT result = attempt(levels, 2, flags);
        // # Windows 7 without the platform update rejects an 11_1 feature request.
        if (result == E_INVALIDARG) result = attempt(levels + 1, 1, flags);
        if (FAILED(result) && (flags & D3D11_CREATE_DEVICE_DEBUG)) {
            const UINT normalFlags = flags & ~D3D11_CREATE_DEVICE_DEBUG;
            result = attempt(levels, 2, normalFlags);
            if (result == E_INVALIDARG) result = attempt(levels + 1, 1, normalFlags);
        }
        return result;
    }

    HRESULT createHardwareSwapChain(HWND window, UINT initialWidth, UINT initialHeight) {
        initializationStage = "D3D11CreateDevice";
        if (!IsWindow(window)) {
            initializationStage = "Direct3D 11 viewport window";
            return E_INVALIDARG;
        }

        struct Candidate {
            ComPtr<IDXGIAdapter1> adapter;
            DXGI_ADAPTER_DESC1 description{};
        };
        std::vector<Candidate> candidates;
        ComPtr<IDXGIFactory1> enumeration;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(enumeration.GetAddressOf())))) {
            for (UINT index = 0; ; ++index) {
                Candidate candidate;
                const HRESULT result = enumeration->EnumAdapters1(index, candidate.adapter.GetAddressOf());
                if (FAILED(result)) break;
                if (SUCCEEDED(candidate.adapter->GetDesc1(&candidate.description)) &&
                    !(candidate.description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
                    candidates.push_back(std::move(candidate));
            }
        }
        // # On hybrid systems prefer the hardware with dedicated graphics memory. Retain other hardware adapters as fallbacks, never silently use WARP.
        std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.description.DedicatedVideoMemory > b.description.DedicatedVideoMemory;
        });

        wchar_t debugValue[8]{};
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        if (GetEnvironmentVariableW(L"REVCS_D3D11_DEBUG", debugValue, 8) == 1 &&
            debugValue[0] == L'1')
            flags |= D3D11_CREATE_DEVICE_DEBUG;

        HRESULT result = E_FAIL;
        for (size_t index = 0; index <= candidates.size(); ++index) {
            auto* candidate = index < candidates.size() ? candidates[index].adapter.Get() : nullptr;
            adapter = candidate ? adapterName(candidates[index].description.Description) : "default hardware adapter";
            initializationStage = "D3D11CreateDevice";
            result = createHardwareDevice(candidate, flags);
            if (FAILED(result)) {
                addAttempt(adapter + ": D3D11CreateDevice", result);
                continue;
            }

            ComPtr<IDXGIDevice> dxgi;
            ComPtr<IDXGIAdapter> selected;
            ComPtr<IDXGIFactory> factory;
            initializationStage = "Query DXGI device";
            result = device.As(&dxgi);
            if (SUCCEEDED(result)) {
                initializationStage = "IDXGIDevice::GetAdapter";
                result = dxgi->GetAdapter(selected.GetAddressOf());
            }
            if (SUCCEEDED(result)) {
                DXGI_ADAPTER_DESC info{};
                if (SUCCEEDED(selected->GetDesc(&info))) adapter = adapterName(info.Description);
                initializationStage = "IDXGIAdapter::GetParent";
                result = selected->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
            }
            if (FAILED(result)) {
                addAttempt(adapter + ": " + initializationStage, result);
                context.Reset();
                device.Reset();
                continue;
            }

            DXGI_SWAP_CHAIN_DESC desc{};
            desc.BufferDesc.Width = std::max(1u, initialWidth);
            desc.BufferDesc.Height = std::max(1u, initialHeight);
            desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BufferDesc.RefreshRate.Numerator = 0;
            desc.BufferDesc.RefreshRate.Denominator = 1;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.OutputWindow = window;
            desc.Windowed = TRUE;
            desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

            initializationStage = "IDXGIFactory::CreateSwapChain";
            for (const UINT buffers : {2u, 1u}) {
                desc.BufferCount = buffers;
                chain.Reset();
                result = factory->CreateSwapChain(device.Get(), &desc, chain.GetAddressOf());
                if (SUCCEEDED(result)) {
                    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
                    return S_OK;
                }
                addAttempt(adapter + ": CreateSwapChain (" + std::to_string(buffers) + " buffers)", result);
            }
            chain.Reset();
            context.Reset();
            device.Reset();
        }
        return result;
    }
    Dx11Program water,finish,sceneFilter,vcsPsp,ps2,neo,lens;
    Dx11Texture lensAtlas;
    const uint8_t* lensPixels=nullptr;
    ComPtr<ID3D11InputLayout> lensLayout;
    ComPtr<ID3D11Buffer> lensVertexBuffer;
    ComPtr<ID3D11BlendState> lensBlend;
    UINT lensBufferSize=0;
    ComPtr<ID3D11RasterizerState> fullscreenRaster;
    static constexpr UINT heatStencilBit=0x20;
    ComPtr<ID3D11DepthStencilState> heatMask,heatComposite;
    ComPtr<ID3D11SamplerState> linearClamp,linearWrap;
    ComPtr<ID3D11PixelShader> softParticlePixel;
    ComPtr<ID3D11Buffer> softParticleConstants;
    Dx11Texture sceneCopy,previousFrame;
    std::array<Dx11Texture,3> ps2Targets;
    std::array<ComPtr<ID3D11RenderTargetView>,3> ps2Views;
    std::array<int,4> previousBlurViewport{};
    Dx11Texture reaction;

    HRESULT create(HWND window, UINT initialWidth, UINT initialHeight, UINT constantBytes) {
        initializationAttempts.clear();
        optionalWarnings.clear();
        HRESULT result = createHardwareSwapChain(window, initialWidth, initialHeight);
        if (FAILED(result)) return result;
        using namespace D3d11Bytecode;
        initializationStage = "CreateVertexShader(VSMain)";
        result=device->CreateVertexShader(VSMain.data(),VSMain.size(),nullptr,vertexShader.GetAddressOf());
        if(FAILED(result))return result;
        initializationStage = "CreatePixelShader(PSMain)";
        result=device->CreatePixelShader(PSMain.data(),PSMain.size(),nullptr,pixelShader.GetAddressOf());
        if(FAILED(result))return result;
        initializationStage = "CreatePixelShader(PSInspection)";
        result=device->CreatePixelShader(PSInspection.data(),PSInspection.size(),nullptr,inspectionPixelShader.GetAddressOf());
        if(FAILED(result))return result;
        initializationStage = "CreateHullShader(HSUltra)";
        result=device->CreateHullShader(HSUltra.data(),HSUltra.size(),nullptr,tessellationHull.GetAddressOf());
        if(SUCCEEDED(result)) {
            initializationStage = "CreateDomainShader(DSUltra)";
            result=device->CreateDomainShader(DSUltra.data(),DSUltra.size(),nullptr,tessellationDomain.GetAddressOf());
        }
        if(FAILED(result)) {
            optionalWarnings = initializationStage + " failed (" + resultText(result) + "); tessellation disabled.";
            tessellationHull.Reset();
            tessellationDomain.Reset();
        }
        const auto elements = Dx11Layouts::view(Dx11Layouts::standard);
        initializationStage = "CreateInputLayout(VSMain)";
        result=device->CreateInputLayout(elements.elements,elements.count,VSMain.data(),VSMain.size(),layout.GetAddressOf());
        if(FAILED(result))return result;
        D3D11_BUFFER_DESC buffer{};
        if (!constantBytes || (constantBytes % 16) != 0 || constantBytes > 65536u) {
            initializationStage = "Material constant buffer size";
            return E_INVALIDARG;
        }
        buffer.ByteWidth=constantBytes;
        buffer.Usage=D3D11_USAGE_DEFAULT;
        buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        initializationStage = "CreateBuffer(material constants)";
        result=device->CreateBuffer(&buffer,nullptr,material.GetAddressOf());
        if(FAILED(result))return result;
        if(tessellationHull && tessellationDomain) {
            buffer.ByteWidth=7*16;
            initializationStage = "CreateBuffer(tessellation constants)";
            result=device->CreateBuffer(&buffer,nullptr,tessellationConstants.GetAddressOf());
            if(FAILED(result)) {
                optionalWarnings = initializationStage + " failed (" + resultText(result) + "); tessellation disabled.";
                tessellationHull.Reset();
                tessellationDomain.Reset();
                tessellationConstants.Reset();
            }
        }
        initializationStage = "CreatePixelShader(PSMoonCaster)";
        result=device->CreatePixelShader(PSMoonCaster.data(),PSMoonCaster.size(),nullptr,moonCaster.GetAddressOf());
        if(FAILED(result))return result;
        initializationStage = "CreatePixelShader(PSSoftParticles)";
        result=device->CreatePixelShader(PSSoftParticles.data(),PSSoftParticles.size(),nullptr,softParticlePixel.GetAddressOf());
        if(FAILED(result))return result;
        buffer.ByteWidth=2*16;
        initializationStage = "CreateBuffer(soft particle constants)";
        result=device->CreateBuffer(&buffer,nullptr,softParticleConstants.GetAddressOf());
        if(FAILED(result))return result;
        buffer.ByteWidth=27*16;
        std::array<float,108> inactiveMoon{};
        const D3D11_SUBRESOURCE_DATA moonData{inactiveMoon.data(),0,0};
        initializationStage = "CreateBuffer(directional and actor shadow constants)";
        result=device->CreateBuffer(&buffer,&moonData,moonConstants.GetAddressOf());
        if(FAILED(result))return result;
        buffer.ByteWidth=16+8*16*3;
        const std::array<uint32_t,100> emptyLights{};
        const D3D11_SUBRESOURCE_DATA lightingData{emptyLights.data(),0,0};
        initializationStage = "CreateBuffer(local light constants)";
        result=device->CreateBuffer(&buffer,&lightingData,localLights.GetAddressOf());
        if(FAILED(result))return result;
        const auto finishElements = Dx11Layouts::view(Dx11Layouts::weaponFinish);
        const auto waterElements = Dx11Layouts::view(Dx11Layouts::water);
        result=water.create(device.Get(),VSWater.data(),VSWater.size(),PSWater.data(),PSWater.size(),waterElements.elements,waterElements.count,37*16);
        if(FAILED(result)) { initializationStage = std::string("water shader: ") + water.failedOperation; return result; }
        result=finish.create(device.Get(),VSWeaponFinish.data(),VSWeaponFinish.size(),PSWeaponFinish.data(),PSWeaponFinish.size(),
            finishElements.elements,finishElements.count,17*16);
        if(FAILED(result)) { initializationStage = std::string("finish shader: ") + finish.failedOperation; return result; }
        result=vcsPsp.create(device.Get(),VSVcsPsp.data(),VSVcsPsp.size(),PSVcsPsp.data(),PSVcsPsp.size(),elements.elements,elements.count,37*16);
        if(FAILED(result)) { initializationStage = std::string("vcsPsp shader: ") + vcsPsp.failedOperation; return result; }
        result=ps2.create(device.Get(),VSStoriesPs2.data(),VSStoriesPs2.size(),PSStoriesPs2.data(),PSStoriesPs2.size(),elements.elements,elements.count,37*16);
        if(FAILED(result)) { initializationStage = std::string("ps2 shader: ") + ps2.failedOperation; return result; }
        result = neo.create(device.Get(), VSVcsNeo.data(), VSVcsNeo.size(), PSVcsNeo.data(), PSVcsNeo.size(),
                            elements.elements, elements.count, 37 * 16);
        if (FAILED(result)) { initializationStage = std::string("Neo shader: ") + neo.failedOperation; return result; }
        result=sceneFilter.create(device.Get(),VSFullscreen.data(),VSFullscreen.size(),PSSceneFilter.data(),PSSceneFilter.size(),
            nullptr,0,48*16);
        if(FAILED(result)) { initializationStage = std::string("sceneFilter shader: ") + sceneFilter.failedOperation; return result; }
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
        initializationStage = "CreateRasterizerState(fullscreen)";
        result=device->CreateRasterizerState(&raster,fullscreenRaster.GetAddressOf());
        if(FAILED(result))return result;
        // # Reserve bit 5 for the mirage. Boat and underwater masks use bits 7 and 6.
        D3D11_DEPTH_STENCIL_DESC heat{};
        heat.DepthEnable=TRUE;
        heat.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        heat.DepthFunc=D3D11_COMPARISON_LESS;
        heat.StencilEnable=TRUE;
        heat.StencilReadMask=heat.StencilWriteMask=heatStencilBit;
        heat.FrontFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
        heat.FrontFace.StencilFailOp=D3D11_STENCIL_OP_KEEP;
        heat.FrontFace.StencilDepthFailOp=D3D11_STENCIL_OP_ZERO;
        heat.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
        heat.BackFace=heat.FrontFace;
        initializationStage = "Heat haze stencil";
        result=device->CreateDepthStencilState(&heat,heatMask.GetAddressOf());
        if(FAILED(result))return result;
        heat.DepthEnable=FALSE;
        heat.FrontFace.StencilFunc=D3D11_COMPARISON_EQUAL;
        heat.FrontFace.StencilPassOp=D3D11_STENCIL_OP_ZERO;
        heat.BackFace=heat.FrontFace;
        result=device->CreateDepthStencilState(&heat,heatComposite.GetAddressOf());
        if(FAILED(result))return result;
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sampler.MaxAnisotropy=1;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc=D3D11_COMPARISON_ALWAYS;
        sampler.MinLOD=0.0f;sampler.MaxLOD=D3D11_FLOAT32_MAX;
        initializationStage = "CreateSamplerState(linear clamp)";
        result=device->CreateSamplerState(&sampler,linearClamp.GetAddressOf());
        if(FAILED(result))return result;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        initializationStage = "CreateSamplerState(linear wrap)";
        result=device->CreateSamplerState(&sampler,linearWrap.GetAddressOf());
        if (FAILED(result)) return result;
        result = targets();
        if (SUCCEEDED(result)) initializationStage = "Ready";
        return result;
    }

    HRESULT createDepth(UINT w,UINT h,ComPtr<ID3D11DepthStencilView>& dsv,
            ComPtr<ID3D11ShaderResourceView>* srv) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.MipLevels=1;desc.ArraySize=1;
        desc.Format=srv?DXGI_FORMAT_R24G8_TYPELESS:DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_DEPTH_STENCIL|(srv?D3D11_BIND_SHADER_RESOURCE:0);
        ComPtr<ID3D11Texture2D> texture;
        HRESULT hr=device->CreateTexture2D(&desc,nullptr,texture.GetAddressOf());
        if(FAILED(hr))return hr;
        D3D11_DEPTH_STENCIL_VIEW_DESC write{};
        write.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;write.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        hr=device->CreateDepthStencilView(texture.Get(),&write,dsv.ReleaseAndGetAddressOf());
        if(FAILED(hr)||!srv)return hr;
        D3D11_SHADER_RESOURCE_VIEW_DESC read{};
        read.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;read.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
        read.Texture2D.MipLevels=1;
        return device->CreateShaderResourceView(texture.Get(),&read,srv->ReleaseAndGetAddressOf());
    }

    HRESULT targets() {
        initializationStage = "IDXGISwapChain::GetBuffer";
        HRESULT hr=chain->GetBuffer(0,IID_PPV_ARGS(back.ReleaseAndGetAddressOf()));
        if(FAILED(hr))return hr;
        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        initializationStage = "CreateRenderTargetView(back buffer)";
        hr=device->CreateRenderTargetView(back.Get(),nullptr,color.ReleaseAndGetAddressOf());
        if(FAILED(hr))return hr;
        initializationStage = "CreateDepth(back buffer depth)";
        hr=createDepth(desc.Width,desc.Height,depth,&depthView);
        if(FAILED(hr))return hr;
        ComPtr<ID3D11Resource> depthResource;
        depth->GetResource(depthResource.GetAddressOf());
        D3D11_DEPTH_STENCIL_VIEW_DESC readOnly{};
        depth->GetDesc(&readOnly);
        readOnly.Flags=D3D11_DSV_READ_ONLY_DEPTH;
        initializationStage = "CreateDepthStencilView(read-only water depth)";
        hr=device->CreateDepthStencilView(depthResource.Get(),&readOnly,waterReadDepth.ReleaseAndGetAddressOf());
        if(FAILED(hr))return hr;
        width=desc.Width;height=desc.Height;
        bindMain();
        return S_OK;
    }

    void bindMain() { context->OMSetRenderTargets(1,color.GetAddressOf(),depth.Get()); }

    HRESULT resize(UINT w,UINT h) {
        if(w==width&&h==height&&depth&&color)return S_OK;
        context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView* empty[2]{};
        context->PSSetShaderResources(0,2,empty);
        color.Reset();depthView.Reset();waterReadDepth.Reset();depth.Reset();back.Reset();
        HRESULT hr=chain->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0);
        return FAILED(hr)?hr:targets();
    }

    HRESULT texture(Dx11Texture& result,UINT w,UINT h,UINT levels,UINT flags=D3D11_BIND_SHADER_RESOURCE,
        DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.MipLevels=levels;desc.ArraySize=1;
        desc.Format=format;desc.SampleDesc.Count=1;desc.BindFlags=flags;
        Dx11Texture fresh;
        HRESULT hr=device->CreateTexture2D(&desc,nullptr,fresh.resource.GetAddressOf());
        if(FAILED(hr))return hr;
        hr=device->CreateShaderResourceView(fresh.resource.Get(),nullptr,fresh.view.GetAddressOf());
        if(FAILED(hr))return hr;
        fresh.width=w;fresh.height=h;fresh.levels=levels;fresh.format=format;
        result=std::move(fresh);
        return S_OK;
    }

    HRESULT uploadDynamic(const void* data,UINT bytes,UINT binding,
        ComPtr<ID3D11Buffer>& buffer,UINT& capacity) {
        if(!bytes||!data)return E_INVALIDARG;
        if(!buffer||bytes>capacity) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=std::max(65536u,bytes);
            desc.BindFlags=binding;desc.Usage=D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> replacement;
            HRESULT hr=device->CreateBuffer(&desc,nullptr,replacement.GetAddressOf());
            if(FAILED(hr))return hr;
            buffer=std::move(replacement);capacity=desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr=context->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped);
        if(FAILED(hr))return hr;
        std::memcpy(mapped.pData,data,bytes);
        context->Unmap(buffer.Get(),0);
        return S_OK;
    }

    HRESULT appendGeometry(const void* data,UINT bytes,UINT binding,UINT initialCapacity,
        ComPtr<ID3D11Buffer>& buffer,UINT& capacity,UINT& cursor,UINT& offset) {
        if(!data||!bytes)return E_INVALIDARG;
        if(!buffer||bytes>capacity) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=std::max(initialCapacity,bytes);
            desc.BindFlags=binding;
            desc.Usage=D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> replacement;
            const HRESULT result=device->CreateBuffer(&desc,nullptr,replacement.GetAddressOf());
            if(FAILED(result))return result;
            buffer=std::move(replacement);
            capacity=desc.ByteWidth;
            cursor=0;
        }
        const auto region=planGeometryStream(capacity,cursor,bytes);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result=context->Map(buffer.Get(),0,
            region.discard?D3D11_MAP_WRITE_DISCARD:D3D11_MAP_WRITE_NO_OVERWRITE,0,&mapped);
        if(FAILED(result))return result;
        std::memcpy(static_cast<unsigned char*>(mapped.pData)+region.offset,data,bytes);
        context->Unmap(buffer.Get(),0);
        offset=region.offset;
        cursor=region.next;
        frameUploadBytes+=bytes;
        return S_OK;
    }

    HRESULT uploadGeometryVertices(const void* data,UINT bytes,UINT& offset) {
        return appendGeometry(data,bytes,D3D11_BIND_VERTEX_BUFFER,4u*1024u*1024u,
            geometryVertices,geometryVertexCapacity,geometryVertexCursor,offset);
    }

    HRESULT uploadGeometryIndices(const uint32_t* data,UINT bytes,UINT& offset) {
        return appendGeometry(data,bytes,D3D11_BIND_INDEX_BUFFER,1024u*1024u,
            geometryIndices,geometryIndexCapacity,geometryIndexCursor,offset);
    }

    HRESULT uploadStream(const void* data,UINT bytes) {
        return uploadDynamic(data,bytes,D3D11_BIND_VERTEX_BUFFER,stream,streamBytes);
    }

    HRESULT uploadIndices(const uint32_t* data,UINT bytes) {
        return uploadDynamic(data,bytes,D3D11_BIND_INDEX_BUFFER,streamIndices,streamIndexBytes);
    }

    HRESULT capture(std::vector<uint8_t>& rgba,int& w,int& h) {
        if(!back)return E_FAIL;
        D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
            return DXGI_ERROR_UNSUPPORTED;
        desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.MiscFlags=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        HRESULT hr=device->CreateTexture2D(&desc,nullptr,staging.GetAddressOf());
        if(FAILED(hr))return hr;
        context->CopyResource(staging.Get(),back.Get());
        rgba.resize(size_t(desc.Width)*desc.Height*4);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr=context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped);
        if(FAILED(hr))return hr;
        w=int(desc.Width);h=int(desc.Height);
        const auto* source=static_cast<const uint8_t*>(mapped.pData);
        for(int y=0;y<h;++y)std::memcpy(rgba.data()+size_t(y)*w*4,source+size_t(y)*mapped.RowPitch,size_t(w)*4);
        context->Unmap(staging.Get(),0);
        return S_OK;
    }
};
}
