// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AeroClusteredLights.h"
#include <d3d11.h>
#include <wrl/client.h>

class AeroClusterBufferDx11 {
public:
    bool prepare(ID3D11Device* device, ID3D11DeviceContext* context,
        const std::vector<CAeroClusterLight>& sources, const float* view,
        const float* projection, int width, int height) {
        ready = false;
        if (!device || !context || sources.empty()) return false;
        if (owner != device) {
            reset();
            owner = device;
        }
        const auto grid = BuildAeroClusterGrid(sources, view, projection, width, height);
        if (grid.eyeLights.empty()) return false;

        std::vector<std::array<uint32_t, 2>> cells(grid.cells.size());
        std::vector<uint32_t> indices;
        std::vector<Light> lights(grid.eyeLights.size());
        for (size_t index = 0; index < grid.cells.size(); ++index) {
            const auto& source = grid.cells[index].lights;
            const size_t count = std::min(source.size(), CAeroClusterGrid::MaxCellLights);
            cells[index] = {uint32_t(indices.size()), uint32_t(count)};
            indices.insert(indices.end(), source.begin(), source.begin() + count);
        }
        if (indices.empty()) return false;
        for (size_t index = 0; index < grid.eyeLights.size(); ++index) {
            const auto& source = grid.eyeLights[index];
            auto& light = lights[index];
            for (unsigned axis = 0; axis < 3; ++axis) {
                light.position[axis] = source.position[axis];
                light.radiance[axis] = std::max(0.0f, source.color[axis]);
                light.direction[axis] = source.direction[axis];
            }
            light.position[3] = source.radius;
            light.radiance[3] = source.directional ? 1.0f : 0.0f;
            light.direction[3] = source.coneCosine;
        }
        if (!constants) {
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = sizeof(Constants);
            description.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            if (FAILED(device->CreateBuffer(&description, nullptr, constants.GetAddressOf()))) return false;
        }
        if (!buffers[0].upload(device, context, cells.data(), UINT(cells.size()), sizeof(cells.front())) ||
            !buffers[1].upload(device, context, indices.data(), UINT(indices.size()), sizeof(indices.front())) ||
            !buffers[2].upload(device, context, lights.data(), UINT(lights.size()), sizeof(lights.front()))) return false;
        data.grid = {float(grid.columns), float(grid.rows), grid.viewScale, 1.0f};
        data.dimensions = {float(grid.width), float(grid.height), float(CAeroClusterGrid::TileSize),
            float(CAeroClusterGrid::MaxCellLights)};
        ready = true;
        return true;
    }

    void bind(ID3D11DeviceContext* context, const D3D11_VIEWPORT& viewport, bool enabled) {
        if (!context) return;
        const bool active = enabled && ready;
        data.grid[3] = active ? 1.0f : 0.0f;
        data.viewport = {viewport.TopLeftX, viewport.TopLeftY, viewport.Width, viewport.Height};
        if (constants) context->UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
        context->PSSetConstantBuffers(6, 1, constants.GetAddressOf());
        ID3D11ShaderResourceView* views[3]{};
        if (active) for (unsigned index = 0; index < 3; ++index) views[index] = buffers[index].view.Get();
        context->PSSetShaderResources(12, 3, views);
    }

    void disable() { ready = false; }
    void reset() {
        for (auto& buffer : buffers) buffer = {};
        constants.Reset();
        owner = nullptr;
        ready = false;
        data = {};
    }

private:
    struct Light {
        std::array<float, 4> position{}, radiance{}, direction{};
    };
    struct Constants {
        std::array<float, 4> grid{}, viewport{}, dimensions{};
    };
    static_assert(sizeof(Light) == 48 && sizeof(Constants) == 48);
    struct Buffer {
        Microsoft::WRL::ComPtr<ID3D11Buffer> resource;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        UINT capacity = 0;

        bool upload(ID3D11Device* device, ID3D11DeviceContext* context,
            const void* values, UINT count, UINT stride) {
            if (!values || !count || count > std::numeric_limits<UINT>::max() / stride - 64) return false;
            if (count > capacity) {
                resource.Reset();
                view.Reset();
                capacity = 0;
                const UINT allocated = (count + 63) / 64 * 64;
                D3D11_BUFFER_DESC description{};
                description.ByteWidth = allocated * stride;
                description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                description.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
                description.StructureByteStride = stride;
                if (FAILED(device->CreateBuffer(&description, nullptr, resource.GetAddressOf()))) return false;
                D3D11_SHADER_RESOURCE_VIEW_DESC access{};
                access.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
                access.Buffer.NumElements = allocated;
                if (FAILED(device->CreateShaderResourceView(resource.Get(), &access, view.GetAddressOf()))) {
                    resource.Reset();
                    return false;
                }
                capacity = allocated;
            }
            const D3D11_BOX region{0, 0, 0, count * stride, 1, 1};
            context->UpdateSubresource(resource.Get(), 0, &region, values, 0, 0);
            return true;
        }
    };
    ID3D11Device* owner = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
    std::array<Buffer, 3> buffers;
    Constants data{};
    bool ready = false;
};
