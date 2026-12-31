// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include <d3dcompiler.h>
#include "src/renderer/Directx11VertexLayouts.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {
struct ReleaseInterface {
    template<typename T> void operator()(T* value) const { value->Release(); }
};
using Blob = std::unique_ptr<ID3DBlob, ReleaseInterface>;

// D3D11_SHADER_DESC::Version encodes the program type in its upper word
// and the shader model as a pair of nibbles in the low byte.
enum class ShaderStage : unsigned { Pixel=0, Vertex=1, Hull=3, Domain=4 , Compute=5};

struct ShaderEntry {
    const wchar_t* file;
    const char* entry;
    const char* profile;
    ShaderStage stage;
};

constexpr ShaderEntry entries[] = {
#define VCS_SHADER(file, name, profile, stage) {L##file, #name, profile, ShaderStage::stage},
#include "D3D11Programs.inc"
#undef VCS_SHADER
};

Dx11Layouts::Layout inputLayoutForEntry(const char* entry) {
    using namespace Dx11Layouts;
    if (std::strcmp(entry, "VSWater") == 0)
        return view(water);
    if (std::strcmp(entry, "VSWeaponFinish") == 0)
        return view(weaponFinish);
    if (std::strcmp(entry, "VSMotion") == 0)
        return view(motion);
    if (std::strcmp(entry, "VSLens") == 0)
        return view(lens);
    if (std::strcmp(entry, "VSFullscreen") == 0)
        return {};
    return view(standard);
}

bool validateVertexInputs(ID3D11ShaderReflection* reflection,
                          const D3D11_SHADER_DESC& description,
                          const ShaderEntry& shader) {
    const auto layout = inputLayoutForEntry(shader.entry);
    for (UINT index = 0; index < description.InputParameters; ++index) {
        D3D11_SIGNATURE_PARAMETER_DESC parameter{};
        if (FAILED(reflection->GetInputParameterDesc(index, &parameter)))
            return false;
        if (parameter.SystemValueType != D3D_NAME_UNDEFINED)
            continue;
        bool found = false;
        for (UINT element = 0; element < layout.count; ++element) {
            const auto& input = layout.elements[element];
            if (_stricmp(input.SemanticName, parameter.SemanticName) == 0 &&
                input.SemanticIndex == parameter.SemanticIndex) {
                found = true;
                break;
            }
        }
        if (!found) {
            std::cerr << shader.entry << " has no vertex layout element for "
                      << parameter.SemanticName << parameter.SemanticIndex << ".\n";
            return false;
        }
    }
    return true;
}

bool validateShaderDevice(const std::vector<Blob>& shaders) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL actualLevel{};
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0 };

    HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 1, D3D11_SDK_VERSION, device.GetAddressOf(), &actualLevel,
        context.GetAddressOf());
    if (FAILED(result)) {
        device.Reset();
        context.Reset();
        result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 1, D3D11_SDK_VERSION, device.GetAddressOf(), &actualLevel,
            context.GetAddressOf());
    }
    if (FAILED(result)) {
        std::cout << "Shader input layouts checked; no Direct3D 11 device is available "
                     "for the additional device check.\n";
        return true;
    }

    for (std::size_t index = 0; index < shaders.size(); ++index) {
        const auto& shader = entries[index];
        const auto* bytes = shaders[index]->GetBufferPointer();
        const SIZE_T size = shaders[index]->GetBufferSize();
        const char* operation = "CreateShader";

        switch (shader.stage) {
        case ShaderStage::Vertex: {
            ComPtr<ID3D11VertexShader> object;
            operation = "CreateVertexShader";
            result = device->CreateVertexShader(bytes, size, nullptr, object.GetAddressOf());
            if (SUCCEEDED(result)) {
                const auto layout = inputLayoutForEntry(shader.entry);
                if (layout.count != 0) {
                    ComPtr<ID3D11InputLayout> input;
                    operation = "CreateInputLayout";
                    result = device->CreateInputLayout(layout.elements, layout.count,
                        bytes, size, input.GetAddressOf());
                }
            }
            break;
        }
        case ShaderStage::Pixel: {
            ComPtr<ID3D11PixelShader> object;
            operation = "CreatePixelShader";
            result = device->CreatePixelShader(bytes, size, nullptr, object.GetAddressOf());
            break;
        }
        case ShaderStage::Hull: {
            ComPtr<ID3D11HullShader> object;
            operation = "CreateHullShader";
            result = device->CreateHullShader(bytes, size, nullptr, object.GetAddressOf());
            break;
        }
        case ShaderStage::Domain: {
            ComPtr<ID3D11DomainShader> object;
            operation = "CreateDomainShader";
            result = device->CreateDomainShader(bytes, size, nullptr, object.GetAddressOf());
            break;
        }
        case ShaderStage::Compute: {
            ComPtr<ID3D11ComputeShader> object;
            operation = "CreateComputeShader";
            result = device->CreateComputeShader(bytes, size, nullptr, object.GetAddressOf());
            break;
        }
        }
        if (FAILED(result)) {
            std::cerr << operation << " failed for " << shader.entry << " (HRESULT 0x"
                      << std::hex << static_cast<unsigned long>(result) << std::dec << ").\n";
            return false;
        }
    }

    std::cout << "Direct3D 11 device accepted all " << shaders.size() << " shader entries.\n";
    return true;
}

Blob compileEntry(const std::filesystem::path& directory, const ShaderEntry& shader) {
    const auto path = directory / shader.file;
    ID3DBlob* bytecode = nullptr;
    ID3DBlob* diagnostics = nullptr;
    const HRESULT result = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
        shader.entry, shader.profile, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0, &bytecode, &diagnostics);
    Blob code(bytecode);
    Blob messages(diagnostics);
    if (messages) {
        std::cerr.write(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize());
    }
    if (FAILED(result) || !code || code->GetBufferSize() < 4 ||
        std::memcmp(code->GetBufferPointer(), "DXBC", 4) != 0) {
        std::cerr << "Failed to compile " << shader.entry << " as " << shader.profile
                  << " (HRESULT 0x" << std::hex << static_cast<unsigned long>(result) << ").\n";
        return {};
    }

    ID3D11ShaderReflection* rawReflection = nullptr;
    const HRESULT reflected = D3DReflect(code->GetBufferPointer(), code->GetBufferSize(),
        IID_ID3D11ShaderReflection, reinterpret_cast<void**>(&rawReflection));
    std::unique_ptr<ID3D11ShaderReflection, ReleaseInterface> reflection(rawReflection);
    D3D11_SHADER_DESC desc{};
    if (FAILED(reflected) || !reflection || FAILED(reflection->GetDesc(&desc)) ||
        (desc.Version >> 16) != static_cast<unsigned>(shader.stage) || (desc.Version & 0xffu) != 0x50u) {
        std::cerr << "Unexpected shader stage or model in " << shader.entry << ".\n";
        return {};
    }
    if (shader.stage == ShaderStage::Vertex &&
        !validateVertexInputs(reflection.get(), desc, shader))
        return {};
    return code;
}

bool writeHeader(const std::filesystem::path& path, const std::vector<Blob>& shaders) {
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    output << "// Shader inputs " REVCS_D3D11_INPUTS "\n"
              "#pragma once\n#include <array>\n\n"
              "namespace D3d11Bytecode {\n";
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < shaders.size(); ++i) {
        output << "inline constexpr std::array<unsigned char, " << shaders[i]->GetBufferSize()
               << "> " << entries[i].entry << " = {\n";
        const auto* bytes = static_cast<const unsigned char*>(shaders[i]->GetBufferPointer());
        for (size_t j = 0; j < shaders[i]->GetBufferSize(); ++j) {
            if (j % 16 == 0) output << "    ";
            output << "0x" << digits[bytes[j] >> 4] << digits[bytes[j] & 15] << ',';
            output << (j % 16 == 15 || j + 1 == shaders[i]->GetBufferSize() ? '\n' : ' ');
        }
        output << "};\n";
    }
    output << "}\n";
    output.close();
    if (output && MoveFileExW(temporary.c_str(), path.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    std::wcerr << L"Could not write " << path << L".\n";
    DeleteFileW(temporary.c_str());
    return false;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::cerr << "Usage: revcs_compile_d3d11_hlsl <shader-directory> <output-header>\n";
        return 2;
    }
    std::error_code error;
    const auto directory = std::filesystem::absolute(argv[1], error);
    if (error) return 1;
    const auto header = std::filesystem::absolute(argv[2], error);
    if (error) return 1;
    // The SDK's standard HLSL include handler resolves from the current directory.
    std::filesystem::current_path(directory, error);
    if (error) {
        std::wcerr << L"Cannot enter shader directory " << directory << L".\n";
        return 1;
    }
    std::vector<Blob> shaders;
    for (const auto& entry : entries) {
        auto compiled = compileEntry(directory, entry);
        if (!compiled) return 1;
        shaders.push_back(std::move(compiled));
    }
    if (!validateShaderDevice(shaders))
        return 1;
    return writeHeader(header, shaders) ? 0 : 1;
}
