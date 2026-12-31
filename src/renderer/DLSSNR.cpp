// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DLSSNR.h"
#include "DLSS.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <system_error>

#ifndef REVCS_HAS_NVIDIA_DLSS_NR
#define REVCS_HAS_NVIDIA_DLSS_NR 0
#endif

#if REVCS_HAS_NVIDIA_DLSS_NR
#include <bcrypt.h>
#include "DLSSNRContract.h"
#include "NRBridgeIdentity.h"

namespace {
using namespace NrContract;

constexpr unsigned long long genericCustomEngineIdentity = 0x0876232CULL;
constexpr const char* projectIdentity = "f86f3411-550f-4d0e-8c6e-0b164b0be952";
constexpr char suppliedRuntimeHash[] =
    "64e8a8b2e74656b475a13952a7f8a39440188549f565acc39a191cfa70b0ae52";

bool ngxFailed(NVSDK_NGX_Result result) {
    return (static_cast<unsigned>(result) & 0xFFF00000u) ==
        static_cast<unsigned>(NVSDK_NGX_Result_Fail);
}

std::string ngxFailure(const char* operation, NVSDK_NGX_Result result, DWORD exception = 0) {
    std::ostringstream text;
    text << "Experimental neural rendering: " << operation << " failed ("
        << (exception ? "exception 0x" : "NGX 0x") << std::hex << std::uppercase
        << std::setw(8) << std::setfill('0')
        << (exception ? exception : static_cast<unsigned long>(result)) << ")";
    if (result == NVSDK_NGX_Result_FAIL_FeatureNotSupported)
        text << "; the supplied runtime does not support this device or driver";
    return text.str();
}

template<class Function>
Function exportedFunction(HMODULE module, const char* name) {
    Function function = nullptr;
    const FARPROC address = module ? GetProcAddress(module, name) : nullptr;
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

struct VerifiedDllFile {
    explicit VerifiedDllFile(const std::filesystem::path& path)
        : handle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)) {}
    ~VerifiedDllFile() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    VerifiedDllFile(const VerifiedDllFile&) = delete;
    VerifiedDllFile& operator=(const VerifiedDllFile&) = delete;
    HANDLE handle;
};

// # Do not allow a verified file to be written or deleted while we load it.
bool verifyDll(const VerifiedDllFile& file, const char (&expected)[65],
    const char* missingMessage, const char* mismatchMessage, std::string& message) {
    if (file.handle == INVALID_HANDLE_VALUE) {
        message = missingMessage;
        return false;
    }
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool success = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
    if (success) success = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::array<unsigned char, 65536> block{};
    while (success) {
        DWORD count = 0;
        if (!ReadFile(file.handle, block.data(), static_cast<DWORD>(block.size()), &count, nullptr)) {
            success = false;
            break;
        }
        if (!count) break;
        success = BCryptHashData(hash, block.data(), count, 0) >= 0;
    }
    std::array<unsigned char, 32> digest{};
    if (success) success = BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!success) {
        message = "Neural rendering could not verify the DLL file.";
        return false;
    }
    constexpr char hex[] = "0123456789abcdef";
    for (std::size_t i = 0; i < digest.size(); ++i) {
        if (hex[digest[i] >> 4] != expected[i * 2] ||
            hex[digest[i] & 15] != expected[i * 2 + 1]) {
            message = mismatchMessage;
            return false;
        }
    }
    return true;
}

NVSDK_NGX_Result guardedInit(BridgeInit bridge, Init function, const wchar_t* path,
    ID3D12Device* device, DWORD& exception) {
    __try {
        return bridge(function, genericCustomEngineIdentity, path, device,
            callerVersion, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

NVSDK_NGX_Result guardedPopulate(BridgePopulate bridge, Populate function,
    NVSDK_NGX_Parameter* parameters, DWORD& exception) {
    __try {
        return bridge(function, parameters);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

NVSDK_NGX_Result guardedCreate(BridgeCreate bridge, Create function,
    ID3D12GraphicsCommandList* commands, NVSDK_NGX_Parameter* parameters,
    NVSDK_NGX_Handle** feature, DWORD& exception) {
    __try {
        return bridge(function, commands, featureNumber, parameters, feature);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

NVSDK_NGX_Result guardedEvaluate(BridgeEvaluate bridge, Evaluate function,
    ID3D12GraphicsCommandList* commands, NVSDK_NGX_Handle* feature,
    NVSDK_NGX_Parameter* parameters, DWORD& exception) {
    __try {
        return bridge(function, commands, feature, parameters, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

NVSDK_NGX_Result guardedRelease(BridgeRelease bridge, Release function,
    NVSDK_NGX_Handle* feature, DWORD& exception) {
    __try {
        return bridge(function, feature);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

NVSDK_NGX_Result guardedShutdown(BridgeShutdown bridge, Shutdown function,
    ID3D12Device* device, DWORD& exception) {
    __try {
        return bridge(function, device);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        exception = GetExceptionCode();
        return NVSDK_NGX_Result_Fail;
    }
}

float strength(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.5f;
}
}
#endif

struct DlssNrDx12::Implementation {
    Microsoft::WRL::ComPtr<ID3D12Device> device;
    std::filesystem::path runtimeDirectory;
    std::filesystem::path dataDirectory;
    bool initializationAttempted = false;
    bool supported = false;
    bool configurationAttempted = false;
    bool featureReady = false;
    unsigned passCount = 0;
    unsigned width = 0;
    unsigned height = 0;
    std::string message = "Experimental neural rendering is not initialized";

#if REVCS_HAS_NVIDIA_DLSS_NR
    HMODULE runtime = nullptr;
    HMODULE bridge = nullptr;
    bool coreInitialized = false;
    bool runtimeInitialized = false;
    NVSDK_NGX_Parameter* parameters = nullptr;
    struct Pass {
        NVSDK_NGX_Handle* feature=nullptr;
        NVSDK_NGX_Parameter* parameters=nullptr;
        bool firstEvaluation=true;
    };
    std::array<Pass,MaxNeuralPasses> passes;
    Init initFunction = nullptr;
    Populate populateFunction = nullptr;
    Create createFunction = nullptr;
    Evaluate evaluateFunction = nullptr;
    Release releaseFunction = nullptr;
    Shutdown shutdownFunction = nullptr;
    BridgeInit bridgeInit = nullptr;
    BridgePopulate bridgePopulate = nullptr;
    BridgeCreate bridgeCreate = nullptr;
    BridgeEvaluate bridgeEvaluate = nullptr;
    BridgeRelease bridgeRelease = nullptr;
    BridgeShutdown bridgeShutdown = nullptr;

    bool commandList(ID3D12GraphicsCommandList* commands) {
        if (!commands || commands->GetType() != D3D12_COMMAND_LIST_TYPE_DIRECT) {
            message = "Experimental neural rendering requires an open direct command list";
            return false;
        }
        Microsoft::WRL::ComPtr<ID3D12Device> owner;
        if (FAILED(commands->GetDevice(IID_PPV_ARGS(owner.GetAddressOf()))) || owner.Get() != device.Get()) {
            message = "Experimental neural rendering: the command list belongs to a different device";
            return false;
        }
        return true;
    }

    bool texture(ID3D12Resource* resource, const char* name, DXGI_FORMAT format, bool output) {
        if (!resource) {
            message = std::string("Experimental neural rendering is missing its ") + name + " texture";
            return false;
        }
        Microsoft::WRL::ComPtr<ID3D12Device> owner;
        if (FAILED(resource->GetDevice(IID_PPV_ARGS(owner.GetAddressOf()))) || owner.Get() != device.Get()) {
            message = std::string("Experimental neural rendering: the ") + name + " texture belongs to a different device";
            return false;
        }
        const D3D12_RESOURCE_DESC description = resource->GetDesc();
        if (description.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            description.Width != width || description.Height != height ||
            description.DepthOrArraySize != 1 || description.MipLevels != 1 ||
            description.SampleDesc.Count != 1 || description.Format != format ||
            (output && !(description.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) ||
            (!output && (description.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))) {
            message = std::string("Experimental neural rendering: the ") + name + " texture has incompatible size, format or access flags";
            return false;
        }
        return true;
    }

    void setDimensions(NVSDK_NGX_Parameter* parameters) {
        parameters->Set("Width", width);
        parameters->Set("Height", height);
        parameters->Set("OutWidth", width);
        parameters->Set("OutHeight", height);
        parameters->Set("ResourceWidth", width);
        parameters->Set("ResourceHeight", height);
        parameters->Set("ResourceOutWidth", width);
        parameters->Set("ResourceOutHeight", height);
        parameters->Set("DLSSNR.InputWidth", width);
        parameters->Set("DLSSNR.InputHeight", height);
        parameters->Set("DLSSNR.Width", width);
        parameters->Set("DLSSNR.Height", height);
        parameters->Set("DLSSNR.OutputWidth", width);
        parameters->Set("DLSSNR.OutputHeight", height);
        parameters->Set("Output.Width", width);
        parameters->Set("Output.Height", height);
        parameters->Set("DLSSNR.Upscaling", 1u);
        parameters->Set("DLSSNR.ScalingRatio", 1.0f);
        parameters->Set("DLSSNR.Scale", 1.0f);
    }

    void setControls(NVSDK_NGX_Parameter* parameters,float intensity, float tone, float structure, unsigned style) {
        parameters->Set("DLSSNR.Enabled", 1u);
        parameters->Set("DLSSNR.Intensity", strength(intensity));
        parameters->Set("DLSSNR.LocalToneStrength", strength(tone));
        parameters->Set("DLSSNR.LocalStructureStrength", strength(structure));
        parameters->Set("DLSSNR.SkinStructureStrength", strength(structure));
        parameters->Set("DLSSNR.Style", std::min(style, 2u));
        parameters->Set("DLSSNR.UseAutoMask", 0u);
        parameters->Set("DLSSNR.UICorrection", 0u);
    }
#endif
};

DlssNrDx12::DlssNrDx12() : implementation(std::make_unique<Implementation>()) {}

DlssNrDx12::~DlssNrDx12() {
    if (!shutdown()) {
        OutputDebugStringA("reVCS: the experimental neural rendering runtime could not shut down; its state remains owned until process exit.\n");
        (void)implementation.release();
    }
}

bool DlssNrDx12::initialize(ID3D12Device* device,
    const std::filesystem::path& writableAppData, const std::filesystem::path& runtimeDirectory) {
    auto& state = *implementation;
    if (state.initializationAttempted && state.device.Get() == device &&
        state.runtimeDirectory == runtimeDirectory && state.dataDirectory == writableAppData)
        return state.supported;
    if (!shutdown()) return false;
    state.initializationAttempted = true;
    state.device = device;
    state.runtimeDirectory = runtimeDirectory;
    state.dataDirectory = writableAppData;
    if (!device) {
        state.message = "Experimental neural rendering requires a Direct3D 12 device";
        return false;
    }
#if REVCS_HAS_NVIDIA_DLSS_NR
    using ReadWindowsVersion = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const auto readWindowsVersion = exportedFunction<ReadWindowsVersion>(
        GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (!readWindowsVersion || readWindowsVersion(&version) != 0 || version.dwMajorVersion < 10 ||
        (version.dwMajorVersion == 10 && version.dwBuildNumber < 16299)) {
        state.message = "Experimental neural rendering requires Windows 10 version 1709 or newer";
        return false;
    }
    if (!runtimeDirectory.is_absolute() || !writableAppData.is_absolute()) {
        state.message = "Experimental neural rendering requires absolute runtime and application-data paths";
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(writableAppData, error);
    if (error) {
        state.message = "Experimental neural rendering cannot create its application-data directory";
        return false;
    }
    const std::filesystem::path runtimePath = runtimeDirectory / L"nvngx_dlssnr.dll";
    const std::filesystem::path bridgePath = runtimeDirectory / L"nvngx.dll";
    const VerifiedDllFile runtimeFile(runtimePath);
    if (!verifyDll(runtimeFile, suppliedRuntimeHash,
        "Neural rendering is not installed. Put the matching nvngx_dlssnr.dll in the neural-rendering folder beside reVCS, then restart.",
        "This nvngx_dlssnr.dll does not match reVCS's supported runtime. The original scene is displayed.",
        state.message)) return false;
    const VerifiedDllFile bridgeFile(bridgePath);
    if (!verifyDll(bridgeFile, NrExpectedBridgeSha256,
        "reVCS's neural-rendering bridge is missing. Restore nvngx.dll from this reVCS build.",
        "The nvngx.dll bridge does not belong to this reVCS build. Restore its original bridge.",
        state.message)) return false;

#ifdef REVCS_VERSION
    const char* engineVersion = REVCS_VERSION;
#else
    const char* engineVersion = "reVCS";
#endif
    NVSDK_NGX_Result result = NVSDK_NGX_D3D12_Init_with_ProjectID(projectIdentity,
        NVSDK_NGX_ENGINE_TYPE_CUSTOM, engineVersion, writableAppData.c_str(), device);
    if (ngxFailed(result)) {
        state.message = ngxFailure("initializing the NGX core with reVCS's project identity", result);
        return false;
    }
    state.coreInitialized = true;
    state.runtime = LoadLibraryExW(runtimePath.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!state.runtime) {
        state.message = "Experimental neural rendering could not load the supplied runtime (Windows error " +
            std::to_string(GetLastError()) + ")";
        return false;
    }
    state.bridge = LoadLibraryExW(bridgePath.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto contractVersion = exportedFunction<BridgeVersion>(state.bridge, "NrBridgeContractVersion");
    if (!contractVersion || contractVersion() != bridgeVersion) {
        state.message = "Experimental neural rendering requires the x64 bridge built with this reVCS source";
        return false;
    }
    state.initFunction = exportedFunction<Init>(state.runtime, "NVSDK_NGX_D3D12_Init_Ext");
    state.populateFunction = exportedFunction<Populate>(state.runtime, "NVSDK_NGX_D3D12_PopulateParameters_Impl");
    state.createFunction = exportedFunction<Create>(state.runtime, "NVSDK_NGX_D3D12_CreateFeature");
    state.evaluateFunction = exportedFunction<Evaluate>(state.runtime, "NVSDK_NGX_D3D12_EvaluateFeature");
    state.releaseFunction = exportedFunction<Release>(state.runtime, "NVSDK_NGX_D3D12_ReleaseFeature");
    state.shutdownFunction = exportedFunction<Shutdown>(state.runtime, "NVSDK_NGX_D3D12_Shutdown1");
    state.bridgeInit = exportedFunction<BridgeInit>(state.bridge, "NVNGXBridge_D3D12_InitExt");
    state.bridgePopulate = exportedFunction<BridgePopulate>(state.bridge, "NVNGXBridge_D3D12_PopulateParameters");
    state.bridgeCreate = exportedFunction<BridgeCreate>(state.bridge, "NVNGXBridge_D3D12_CreateFeature");
    state.bridgeEvaluate = exportedFunction<BridgeEvaluate>(state.bridge, "NVNGXBridge_D3D12_EvaluateFeature");
    state.bridgeRelease = exportedFunction<BridgeRelease>(state.bridge, "NVNGXBridge_D3D12_ReleaseFeature");
    state.bridgeShutdown = exportedFunction<BridgeShutdown>(state.bridge, "NVNGXBridge_D3D12_Shutdown1");
    if (!state.initFunction || !state.populateFunction || !state.createFunction || !state.evaluateFunction ||
        !state.releaseFunction || !state.shutdownFunction || !state.bridgeInit || !state.bridgePopulate ||
        !state.bridgeCreate || !state.bridgeEvaluate || !state.bridgeRelease || !state.bridgeShutdown) {
        state.message = "Experimental neural rendering: the supplied runtime or rebuilt bridge is missing a required export";
        return false;
    }
    DWORD exception = 0;
    result = guardedInit(state.bridgeInit, state.initFunction, runtimePath.c_str(), device, exception);
    if (ngxFailed(result)) {
        state.message = ngxFailure("initializing the supplied NR runtime", result, exception);
        return false;
    }
    state.runtimeInitialized = true;
    result = NVSDK_NGX_D3D12_GetCapabilityParameters(&state.parameters);
    if (ngxFailed(result) || !state.parameters) {
        state.message = ngxFailure("reading NGX capabilities", result);
        return false;
    }
    result = guardedPopulate(state.bridgePopulate, state.populateFunction, state.parameters, exception);
    if (ngxFailed(result)) {
        state.message = ngxFailure("reading the supplied NR capabilities", result, exception);
        return false;
    }
    state.supported = true;
    state.message = "Experimental neural rendering runtime loaded; feature creation is pending";
    return true;
#else
    state.message = "This build does not include experimental neural rendering";
    return false;
#endif
}

bool DlssNrDx12::configure(ID3D12GraphicsCommandList* commandList, unsigned width, unsigned height, unsigned passes) {
    auto& state = *implementation;
#if REVCS_HAS_NVIDIA_DLSS_NR
    if (!state.supported) return false;
    passes=NeuralPassCount(passes);
    if (state.configurationAttempted && state.width == width && state.height == height && state.passCount==passes)
        return state.featureReady;
    if (!state.commandList(commandList)) return false;
    if (width < 64 || height < 32 || width > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        height > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        state.message = "Experimental neural rendering received an unsupported viewport size";
        return false;
    }
    if (!releaseFeature()) return false;
    state.configurationAttempted = true;
    state.width = width;
    state.height = height;
    state.passCount=passes;
    for(unsigned index=0;index<passes;++index) {
        auto& pass=state.passes[index];
        DWORD exception=0;
        auto result=NVSDK_NGX_D3D12_AllocateParameters(&pass.parameters);
        if (!ngxFailed(result)&&pass.parameters)
            result=guardedPopulate(state.bridgePopulate,state.populateFunction,pass.parameters,exception);
        if (ngxFailed(result)||!pass.parameters) {
            state.message = ngxFailure("preparing NR creation parameters", result, exception)+
                " Pass "+std::to_string(index+1)+" was not created.";
            return false;
        }
        state.setDimensions(pass.parameters);
        state.setControls(pass.parameters,0.5f, 0.5f, 0.5f, 0);
        pass.parameters->Set("CreationNodeMask", 1u);
        pass.parameters->Set("VisibilityNodeMask", 1u);
        pass.parameters->Set("PerfQualityValue", static_cast<int>(NVSDK_NGX_PerfQuality_Value_DLAA));
        pass.parameters->Set("DLSS.Feature.Create.Flags", static_cast<int>(
            NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure));
        pass.parameters->Set("DLSS.Enable.Output.Subrects", 0);
        pass.parameters->Set("DLSS.Denoise.Mode", 1);
        pass.parameters->Set("DLSS.Roughness.Mode", 0u);
        pass.parameters->Set("DLSS.Use.HW.Depth", 1u);
        pass.parameters->Set("DLSSNR.Hint.Render.Preset", 1u);
        pass.parameters->Set("DLSSNR.DepthInverted", 0u);
        result = guardedCreate(state.bridgeCreate, state.createFunction, commandList,
            pass.parameters, &pass.feature, exception);
        for(unsigned prior=0;pass.feature&&prior<index;++prior)if(pass.feature==state.passes[prior].feature) {
            pass.feature=nullptr;
            state.message="The runtime did not provide independent history for neural pass "+std::to_string(index+1);
            return false;
        }
        if (ngxFailed(result) || !pass.feature) {
            state.message = ngxFailure("creating the NR feature", result, exception)+
                " Pass "+std::to_string(index+1)+" was not created.";
            return false;
        }
        pass.firstEvaluation = true;
    }
    state.featureReady = true;
    state.message = "Experimental neural rendering is ready";
    return true;
#else
    (void)commandList;
    (void)width;
    (void)height;
    (void)passes;
    state.message = "This build does not include experimental neural rendering";
    return false;
#endif
}

bool DlssNrDx12::record(ID3D12GraphicsCommandList* commandList, const DlssNrFrameDx12& frame, unsigned index) {
    auto& state = *implementation;
#if REVCS_HAS_NVIDIA_DLSS_NR
    if (!state.supported || !state.featureReady || index>=state.passCount) return false;
    auto& pass=state.passes[index];
    if(!pass.feature||!pass.parameters)return false;
    if (frame.width != state.width || frame.height != state.height) {
        state.message = "Experimental neural rendering must be configured again after a viewport resize";
        return false;
    }
    if (!state.commandList(commandList) ||
        !state.texture(frame.color, "color", DXGI_FORMAT_R16G16B16A16_FLOAT, false) ||
        !state.texture(frame.depth, "depth", DXGI_FORMAT_R32_FLOAT, false) ||
        !state.texture(frame.motionVectors, "motion-vector", DXGI_FORMAT_R32G32_FLOAT, false) ||
        !state.texture(frame.output, "output", DXGI_FORMAT_R16G16B16A16_FLOAT, true)) return false;
    if (frame.color == frame.output || frame.depth == frame.output || frame.motionVectors == frame.output) {
        state.message = "Experimental neural rendering requires a separate output texture";
        return false;
    }
    auto* parameters = pass.parameters;
    state.setDimensions(parameters);
    state.setControls(parameters,frame.intensity, frame.tone, frame.structure, frame.style);
    parameters->Set("Color", frame.color);
    parameters->Set("Depth", frame.depth);
    parameters->Set("MotionVectors", frame.motionVectors);
    parameters->Set("Output", frame.output);
    parameters->Set("DLSSNR.Color", frame.color);
    parameters->Set("DLSSNR.Depth", frame.depth);
    parameters->Set("DLSSNR.MVec", frame.motionVectors);
    parameters->Set("DLSSNR.Output", frame.output);
    const int reset = (frame.reset || pass.firstEvaluation) ? 1 : 0;
    parameters->Set("Reset", reset);
    parameters->Set("DLSSNR.Reset", reset);
    parameters->Set("Jitter.Offset.X", 0.0f);
    parameters->Set("Jitter.Offset.Y", 0.0f);
    parameters->Set("MV.Scale.X", 1.0f);
    parameters->Set("MV.Scale.Y", 1.0f);
    parameters->Set("DLSSNR.JitterOffsetX", 0.0f);
    parameters->Set("DLSSNR.JitterOffsetY", 0.0f);
    parameters->Set("DLSSNR.MVecScaleX", 1.0f);
    parameters->Set("DLSSNR.MVecScaleY", 1.0f);
    parameters->Set("DLSS.Pre.Exposure", 1.0f);
    parameters->Set("DLSS.Exposure.Scale", 1.0f);
    parameters->Set(NVSDK_NGX_Parameter_FrameTimeDeltaInMsec,
        std::isfinite(frame.elapsedMilliseconds) ? std::clamp(frame.elapsedMilliseconds, 0.0f, 1000.0f) : 0.0f);
    parameters->Set("DLSS.Render.Subrect.Dimensions.Width", state.width);
    parameters->Set("DLSS.Render.Subrect.Dimensions.Height", state.height);
    parameters->Set("DLSS.Input.Color.Subrect.Base.X", 0u);
    parameters->Set("DLSS.Input.Color.Subrect.Base.Y", 0u);
    parameters->Set("DLSS.Input.Depth.Subrect.Base.X", 0u);
    parameters->Set("DLSS.Input.Depth.Subrect.Base.Y", 0u);
    parameters->Set("DLSS.Input.MV.Subrect.Base.X", 0u);
    parameters->Set("DLSS.Input.MV.Subrect.Base.Y", 0u);
    parameters->Set("DLSS.Output.Subrect.Base.X", 0u);
    parameters->Set("DLSS.Output.Subrect.Base.Y", 0u);
    parameters->Set("DLSSNR.ColorSubrectBaseX", 0);
    parameters->Set("DLSSNR.ColorSubrectBaseY", 0);
    parameters->Set("DLSSNR.ColorSubrectWidth", static_cast<int>(state.width));
    parameters->Set("DLSSNR.ColorSubrectHeight", static_cast<int>(state.height));
    parameters->Set("DLSSNR.DepthSubrectBaseX", 0);
    parameters->Set("DLSSNR.DepthSubrectBaseY", 0);
    parameters->Set("DLSSNR.DepthSubrectWidth", static_cast<int>(state.width));
    parameters->Set("DLSSNR.DepthSubrectHeight", static_cast<int>(state.height));
    parameters->Set("DLSSNR.MVecSubrectBaseX", 0);
    parameters->Set("DLSSNR.MVecSubrectBaseY", 0);
    parameters->Set("DLSSNR.MVecSubrectWidth", static_cast<int>(state.width));
    parameters->Set("DLSSNR.MVecSubrectHeight", static_cast<int>(state.height));
    parameters->Set("DLSSNR.OutputSubrectBaseX", 0);
    parameters->Set("DLSSNR.OutputSubrectBaseY", 0);
    parameters->Set("DLSSNR.OutputSubrectWidth", static_cast<int>(state.width));
    parameters->Set("DLSSNR.OutputSubrectHeight", static_cast<int>(state.height));
    parameters->Set("DLSSNR.DepthInverted", 0u);
    DWORD exception = 0;
    const NVSDK_NGX_Result result = guardedEvaluate(state.bridgeEvaluate, state.evaluateFunction,
        commandList, pass.feature, parameters, exception);
    if (ngxFailed(result)) {
        state.message = ngxFailure("recording NR evaluation", result, exception)+" Pass "+std::to_string(index+1)+" did not complete.";
        return false;
    }
    pass.firstEvaluation = false;
    state.message = "Experimental neural rendering is active (supplied runtime)";
    return true;
#else
    (void)commandList;
    (void)frame;
    (void)index;
    state.message = "This build does not include experimental neural rendering";
    return false;
#endif
}

bool DlssNrDx12::releaseFeature() {
    auto& state = *implementation;
#if REVCS_HAS_NVIDIA_DLSS_NR
    for(auto& pass:state.passes) {
        if (pass.feature) {
            DWORD exception = 0;
            const auto result=guardedRelease(state.bridgeRelease,state.releaseFunction,pass.feature,exception);
            if(ngxFailed(result)) {
                state.message=ngxFailure("releasing the NR feature",result,exception);
                return false;
            }
            pass.feature=nullptr;
        }
        if(pass.parameters) {
            const auto result=NVSDK_NGX_D3D12_DestroyParameters(pass.parameters);
            if(ngxFailed(result)) {
                state.message=ngxFailure("releasing NR pass parameters",result);
                return false;
            }
            pass.parameters=nullptr;
        }
        pass.firstEvaluation=true;
    }
#endif
    state.configurationAttempted = false;
    state.featureReady = false;
    state.passCount=0;
    state.width = state.height = 0;
    return true;
}

bool DlssNrDx12::shutdown() {
    auto& state = *implementation;
    if (!releaseFeature()) return false;
#if REVCS_HAS_NVIDIA_DLSS_NR
    if (state.parameters) {
        const NVSDK_NGX_Result result = NVSDK_NGX_D3D12_DestroyParameters(state.parameters);
        if (ngxFailed(result)) {
            state.message = ngxFailure("releasing NR parameters", result);
            return false;
        }
        state.parameters = nullptr;
    }
    if (state.runtimeInitialized) {
        DWORD exception = 0;
        const NVSDK_NGX_Result result = guardedShutdown(state.bridgeShutdown, state.shutdownFunction,
            state.device.Get(), exception);
        if (ngxFailed(result)) {
            state.message = ngxFailure("shutting down the NR runtime", result, exception);
            return false;
        }
        state.runtimeInitialized = false;
    }
    if (state.coreInitialized) {
        const NVSDK_NGX_Result result = NVSDK_NGX_D3D12_Shutdown1(state.device.Get());
        if (ngxFailed(result)) {
            state.message = ngxFailure("shutting down the NR NGX core", result);
            return false;
        }
        state.coreInitialized = false;
    }
    if (state.bridge) FreeLibrary(state.bridge);
    if (state.runtime) FreeLibrary(state.runtime);
    state.bridge = state.runtime = nullptr;
#endif
    state.supported = false;
    state.initializationAttempted = false;
    state.device.Reset();
    state.runtimeDirectory.clear();
    state.dataDirectory.clear();
    return true;
}

bool DlssNrDx12::available() const {
    return implementation->supported;
}

bool DlssNrDx12::configured() const {
#if REVCS_HAS_NVIDIA_DLSS_NR
    return implementation->featureReady;
#else
    return false;
#endif
}

const std::string& DlssNrDx12::status() const {
    return implementation->message;
}
