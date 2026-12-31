// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ParticleField.h"
#include "D3D11Bytecode.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstring>

class CParticleCompute11 {
public:
    bool begin(ID3D11Device* device,ID3D11DeviceContext* context,
        const std::vector<CParticle>& particles,float seconds,const CVector& wind) {
        active=false;
        if(!device||!context||particles.empty()||particles.size()>65536||!std::isfinite(seconds)||
            !std::isfinite(wind.x)||!std::isfinite(wind.y)||!std::isfinite(wind.z))return false;
        if(owner!=device) {*this={};owner=device;}
        if(!compute&&!attempted) {
            attempted=true;
            using namespace D3d11Bytecode;
            if(FAILED(device->CreateComputeShader(CSParticleFlow.data(),CSParticleFlow.size(),nullptr,compute.GetAddressOf()))||
                FAILED(device->CreateVertexShader(VSSoftParticles.data(),VSSoftParticles.size(),nullptr,vertex.GetAddressOf()))) {
                compute.Reset();vertex.Reset();return false;
            }
            D3D11_BUFFER_DESC description{};
            description.ByteWidth=32;description.Usage=D3D11_USAGE_DEFAULT;
            description.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(device->CreateBuffer(&description,nullptr,constants.GetAddressOf()))) {
                compute.Reset();vertex.Reset();return false;
            }
        }
        if(!compute)return false;
        if(particles.size()>capacity&&!allocate(device,UINT((particles.size()+63)/64)*64))return false;
        const auto inputs=ParticleFlowInputs(particles);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(input.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return false;
        std::memcpy(mapped.pData,inputs.data(),inputs.size()*sizeof(CParticleFlowInput));
        context->Unmap(input.Get(),0);
        struct Constants {std::array<float,4> windTime;std::array<uint32_t,4> count;} state{
            {wind.x,wind.y,wind.z,seconds},{uint32_t(inputs.size()),0,0,0}};
        context->UpdateSubresource(constants.Get(),0,nullptr,&state,0,0);
        Microsoft::WRL::ComPtr<ID3D11ComputeShader> previousShader;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> previousInput;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> previousOutput;
        Microsoft::WRL::ComPtr<ID3D11Buffer> previousConstants;
        context->CSGetShader(previousShader.GetAddressOf(),nullptr,nullptr);
        context->CSGetShaderResources(0,1,previousInput.GetAddressOf());
        context->CSGetUnorderedAccessViews(0,1,previousOutput.GetAddressOf());
        context->CSGetConstantBuffers(0,1,previousConstants.GetAddressOf());
        context->CSSetShader(compute.Get(),nullptr,0);
        context->CSSetShaderResources(0,1,inputView.GetAddressOf());
        context->CSSetUnorderedAccessViews(0,1,outputWrite.GetAddressOf(),nullptr);
        context->CSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->Dispatch(UINT((inputs.size()+63)/64),1,1);
        context->CSSetUnorderedAccessViews(0,1,previousOutput.GetAddressOf(),nullptr);
        context->CSSetShaderResources(0,1,previousInput.GetAddressOf());
        context->CSSetConstantBuffers(0,1,previousConstants.GetAddressOf());
        context->CSSetShader(previousShader.Get(),nullptr,0);
        active=true;
        return true;
    }
    bool ready()const{return active;}
    ID3D11VertexShader* vertexShader()const{return vertex.Get();}
    ID3D11ShaderResourceView* offsets()const{return active?outputView.Get():nullptr;}
    void end(ID3D11DeviceContext* context) {
        if(context) {ID3D11ShaderResourceView* empty=nullptr;context->VSSetShaderResources(11,1,&empty);}
        active=false;
    }

private:
    ID3D11Device* owner=nullptr;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> compute;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex;
    Microsoft::WRL::ComPtr<ID3D11Buffer> input,output,constants;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> inputView,outputView;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> outputWrite;
    UINT capacity=0;
    bool attempted=false,active=false;

    bool allocate(ID3D11Device* device,UINT count) {
        input.Reset();output.Reset();inputView.Reset();outputView.Reset();outputWrite.Reset();capacity=0;
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth=count*sizeof(CParticleFlowInput);
        buffer.Usage=D3D11_USAGE_DYNAMIC;
        buffer.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        buffer.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        buffer.StructureByteStride=sizeof(CParticleFlowInput);
        if(FAILED(device->CreateBuffer(&buffer,nullptr,input.GetAddressOf())))return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC resource{};
        resource.Format=DXGI_FORMAT_UNKNOWN;resource.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
        resource.Buffer.NumElements=count;
        if(FAILED(device->CreateShaderResourceView(input.Get(),&resource,inputView.GetAddressOf())))return false;
        buffer.ByteWidth=count*16;buffer.Usage=D3D11_USAGE_DEFAULT;
        buffer.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        buffer.CPUAccessFlags=0;buffer.StructureByteStride=16;
        if(FAILED(device->CreateBuffer(&buffer,nullptr,output.GetAddressOf()))||
            FAILED(device->CreateShaderResourceView(output.Get(),&resource,outputView.GetAddressOf())))return false;
        D3D11_UNORDERED_ACCESS_VIEW_DESC write{};
        write.Format=DXGI_FORMAT_UNKNOWN;write.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;write.Buffer.NumElements=count;
        if(FAILED(device->CreateUnorderedAccessView(output.Get(),&write,outputWrite.GetAddressOf())))return false;
        capacity=count;
        return true;
    }
};
