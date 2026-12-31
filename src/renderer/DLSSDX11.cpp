// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DLSSDX11.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <system_error>

#ifndef REVCS_HAS_NVIDIA_DLSS
#define REVCS_HAS_NVIDIA_DLSS 0
#endif

#if REVCS_HAS_NVIDIA_DLSS
#include <nvsdk_ngx_helpers.h>
#endif

struct DlssDx11::Implementation {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    bool initializationAttempted = false;
    bool initialized = false;
    bool supported = false;
    bool configurationAttempted = false;
    bool autoExposure = true;
    bool firstEvaluation = true;
    DlssMode requestedMode = DlssMode::Off;
    DlssMode activeMode = DlssMode::Off;
    unsigned renderWidth = 0;
    unsigned renderHeight = 0;
    unsigned outputWidth = 0;
    unsigned outputHeight = 0;
    std::string message = "DLSS is not initialized";

#if REVCS_HAS_NVIDIA_DLSS
    NVSDK_NGX_Parameter* parameters = nullptr;
    NVSDK_NGX_Handle* feature = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Query> completion;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pendingColor;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pendingDepth;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pendingMotion;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pendingOutput;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pendingExposure;
    bool gpuWorkPending = false;
    bool draining = false;

    static bool failed(NVSDK_NGX_Result result) {
        return (static_cast<unsigned>(result) & 0xFFF00000u) ==
            static_cast<unsigned>(NVSDK_NGX_Result_Fail);
    }

    static std::string failure(const char* operation, NVSDK_NGX_Result result) {
        std::ostringstream text;
        text << operation << " failed (NGX 0x" << std::hex << std::uppercase
            << std::setw(8) << std::setfill('0') << static_cast<unsigned>(result) << ")";
        return text.str();
    }

    static bool qualityValue(DlssMode mode, NVSDK_NGX_PerfQuality_Value& quality) {
        switch (mode) {
        case DlssMode::DLAA: quality = NVSDK_NGX_PerfQuality_Value_DLAA; return true;
        case DlssMode::Quality: quality = NVSDK_NGX_PerfQuality_Value_MaxQuality; return true;
        case DlssMode::Balanced: quality = NVSDK_NGX_PerfQuality_Value_Balanced; return true;
        case DlssMode::Performance: quality = NVSDK_NGX_PerfQuality_Value_MaxPerf; return true;
        case DlssMode::UltraPerformance:
            quality = NVSDK_NGX_PerfQuality_Value_UltraPerformance;
            return true;
        default: return false;
        }
    }

    bool dimensions(DlssMode mode, unsigned targetWidth, unsigned targetHeight,
        unsigned& optimalWidth, unsigned& optimalHeight, unsigned& minimumWidth,
        unsigned& minimumHeight, unsigned& maximumWidth, unsigned& maximumHeight) {
        optimalWidth = optimalHeight = minimumWidth = minimumHeight = maximumWidth = maximumHeight = 0;
        if (!supported) return false;
        if (targetWidth < 64 || targetHeight < 32) {
            message = "DLSS requires an output viewport of at least 64 x 32 pixels";
            return false;
        }
        NVSDK_NGX_PerfQuality_Value quality{};
        if (!qualityValue(mode, quality)) {
            message = "DLSS mode is not supported";
            return false;
        }
        NVSDK_NGX_Parameter* capabilities = nullptr;
        NVSDK_NGX_Result result = NVSDK_NGX_D3D11_GetCapabilityParameters(&capabilities);
        if (Implementation::failed(result) || !capabilities) {
            message = failure("Reading DLSS capabilities", result);
            if (capabilities) NVSDK_NGX_D3D11_DestroyParameters(capabilities);
            return false;
        }
        float unusedSharpness = 0.0f;
        result = NGX_DLSS_GET_OPTIMAL_SETTINGS(capabilities, targetWidth, targetHeight, quality,
            &optimalWidth, &optimalHeight, &maximumWidth, &maximumHeight,
            &minimumWidth, &minimumHeight, &unusedSharpness);
        NVSDK_NGX_D3D11_DestroyParameters(capabilities);
        if (Implementation::failed(result)) {
            message = failure("Querying DLSS resolution", result);
            return false;
        }
        if (!optimalWidth || !optimalHeight) {
            message = std::string(DlssModeName(mode)) + " is unavailable at this output resolution";
            return false;
        }
        if (!minimumWidth) minimumWidth = optimalWidth;
        if (!minimumHeight) minimumHeight = optimalHeight;
        if (!maximumWidth) maximumWidth = optimalWidth;
        if (!maximumHeight) maximumHeight = optimalHeight;
        if (mode == DlssMode::DLAA) {
            optimalWidth = minimumWidth = maximumWidth = targetWidth;
            optimalHeight = minimumHeight = maximumHeight = targetHeight;
        }
        return true;
    }

    bool texture(ID3D11Texture2D* resource, const char* name, unsigned x, unsigned y,
        unsigned width, unsigned height, UINT requiredBinding, bool motion = false) {
        if (!resource) {
            message = std::string("DLSS is missing the ") + name + " texture";
            return false;
        }
        Microsoft::WRL::ComPtr<ID3D11Device> owner;
        resource->GetDevice(owner.GetAddressOf());
        if (owner.Get() != device.Get()) {
            message = std::string("DLSS ") + name + " texture belongs to a different device";
            return false;
        }
        D3D11_TEXTURE2D_DESC description{};
        resource->GetDesc(&description);
        if (description.ArraySize != 1 || description.SampleDesc.Count != 1 ||
            (description.BindFlags & requiredBinding) != requiredBinding ||
            x > description.Width || width > description.Width - x ||
            y > description.Height || height > description.Height - y) {
            message = std::string("DLSS ") + name + " texture has incompatible size or access flags";
            return false;
        }
        if (motion && description.Format != DXGI_FORMAT_R16G16_FLOAT &&
            description.Format != DXGI_FORMAT_R32G32_FLOAT) {
            message = "DLSS motion vectors must use RG16F or RG32F";
            return false;
        }
        return true;
    }

    bool finishGpuWork() {
        if (!gpuWorkPending) return true;
        const bool deviceRemoved = !device || FAILED(device->GetDeviceRemovedReason());
        if (!deviceRemoved) {
            if (!context || !completion) {
                message = "DLSS cannot confirm GPU completion; its resources are still retained";
                return false;
            }
            if (!draining) {
                context->End(completion.Get());
                context->Flush();
                draining = true;
            }
            const ULONGLONG deadline = GetTickCount64() + 250;
            for (;;) {
                const HRESULT result = context->GetData(completion.Get(), nullptr, 0,
                    D3D11_ASYNC_GETDATA_DONOTFLUSH);
                if (result == S_OK) break;
                if (FAILED(device->GetDeviceRemovedReason())) break;
                if (FAILED(result)) {
                    message = "DLSS GPU completion query failed; its resources are still retained";
                    return false;
                }
                if (GetTickCount64() >= deadline) {
                    message = "DLSS is waiting for the GPU; its resources are still retained";
                    return false;
                }
                Sleep(1);
            }
        }
        gpuWorkPending = false;
        draining = false;
        pendingColor.Reset();
        pendingDepth.Reset();
        pendingMotion.Reset();
        pendingOutput.Reset();
        pendingExposure.Reset();
        return true;
    }

    bool disposeFeature() {
        if (!finishGpuWork()) return false;
        if (feature) {
            const NVSDK_NGX_Result result = NVSDK_NGX_D3D11_ReleaseFeature(feature);
            if (failed(result)) {
                message = failure("Releasing DLSS", result);
                return false;
            }
            feature = nullptr;
            activeMode = DlssMode::Off;
        }
        if (parameters) {
            const NVSDK_NGX_Result result = NVSDK_NGX_D3D11_DestroyParameters(parameters);
            if (failed(result)) {
                message = failure("Releasing DLSS parameters", result);
                return false;
            }
            parameters = nullptr;
        }
        activeMode = DlssMode::Off;
        firstEvaluation = true;
        return true;
    }
#endif
};

DlssDx11::DlssDx11() : implementation(std::make_unique<Implementation>()) {}

DlssDx11::~DlssDx11() {
    if (!shutdown()) {
        OutputDebugStringA("reVCS: DLSS shutdown could not confirm GPU completion; pending resources remain owned until process exit.\n");
        (void)implementation.release();
    }
}

bool DlssDx11::initialize(ID3D11Device* device, const std::filesystem::path& writableAppData) {
    auto& state = *implementation;
    if (state.initializationAttempted && state.device.Get() == device) return state.supported;
    if (!shutdown()) return false;
    state.initializationAttempted = true;
    state.device = device;
    if (!device) {
        state.message = "DLSS requires a Direct3D 11 device";
        return false;
    }
#if REVCS_HAS_NVIDIA_DLSS
    const HMODULE systemModule = GetModuleHandleW(L"ntdll.dll");
    using ReadWindowsVersion = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const FARPROC versionAddress = systemModule ? GetProcAddress(systemModule, "RtlGetVersion") : nullptr;
    ReadWindowsVersion readWindowsVersion = nullptr;
    static_assert(sizeof(readWindowsVersion) == sizeof(versionAddress));
    std::memcpy(&readWindowsVersion, &versionAddress, sizeof(readWindowsVersion));
    RTL_OSVERSIONINFOW windowsVersion{};
    windowsVersion.dwOSVersionInfoSize = sizeof(windowsVersion);
    if (!readWindowsVersion || readWindowsVersion(&windowsVersion) != 0) {
        state.message = "DLSS could not verify the required Windows version";
        return false;
    }
    if (windowsVersion.dwMajorVersion < 10 ||
        (windowsVersion.dwMajorVersion == 10 && windowsVersion.dwBuildNumber < 16299)) {
        state.message = "DLSS requires Windows 10 version 1709 or newer";
        return false;
    }
    if (device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) {
        state.message = "DLSS requires Direct3D feature level 11.0 or newer";
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC adapterDescription{};
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(dxgiDevice.GetAddressOf()))) &&
        SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) &&
        SUCCEEDED(adapter->GetDesc(&adapterDescription)) && adapterDescription.VendorId != 0x10de) {
        state.message = "DLSS requires an NVIDIA RTX GPU; the selected adapter is not NVIDIA";
        return false;
    }
    if (writableAppData.empty()) {
        state.message = "DLSS requires a writable application data directory";
        return false;
    }
    std::error_code directoryError;
    std::filesystem::create_directories(writableAppData, directoryError);
    if (directoryError) {
        state.message = "DLSS could not open its application data directory: " + directoryError.message();
        return false;
    }
    device->GetImmediateContext(state.context.GetAddressOf());
    if (!state.context) {
        state.message = "DLSS requires the Direct3D 11 immediate context";
        return false;
    }
    D3D11_QUERY_DESC completionDescription{};
    completionDescription.Query = D3D11_QUERY_EVENT;
    if (FAILED(device->CreateQuery(&completionDescription, state.completion.GetAddressOf()))) {
        state.message = "DLSS could not create its GPU completion query";
        return false;
    }
    constexpr const char* projectId = "f86f3411-550f-4d0e-8c6e-0b164b0be952";
#ifdef REVCS_VERSION
    constexpr const char* engineVersion = REVCS_VERSION;
#else
    constexpr const char* engineVersion = "unknown";
#endif
    const std::wstring dataPath = writableAppData.wstring();
    NVSDK_NGX_Result result = NVSDK_NGX_D3D11_Init_with_ProjectID(projectId,
        NVSDK_NGX_ENGINE_TYPE_CUSTOM, engineVersion, dataPath.c_str(), device,
        nullptr, NVSDK_NGX_Version_API);
    if (Implementation::failed(result)) {
        state.message = Implementation::failure("Initializing NVIDIA NGX", result);
        return false;
    }
    state.initialized = true;
    NVSDK_NGX_Parameter* capabilities = nullptr;
    result = NVSDK_NGX_D3D11_GetCapabilityParameters(&capabilities);
    if (Implementation::failed(result) || !capabilities) {
        state.message = Implementation::failure("Reading DLSS capabilities", result);
        if (capabilities) NVSDK_NGX_D3D11_DestroyParameters(capabilities);
        NVSDK_NGX_D3D11_Shutdown1(device);
        state.initialized = false;
        return false;
    }
    int supported = 0;
    int needsDriver = 0;
    unsigned minimumMajor = 0;
    unsigned minimumMinor = 0;
    const NVSDK_NGX_Result supportedResult = NVSDK_NGX_Parameter_GetI(capabilities,
        NVSDK_NGX_Parameter_SuperSampling_Available, &supported);
    NVSDK_NGX_Parameter_GetI(capabilities, NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver,
        &needsDriver);
    NVSDK_NGX_Parameter_GetUI(capabilities, NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMajor,
        &minimumMajor);
    NVSDK_NGX_Parameter_GetUI(capabilities, NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMinor,
        &minimumMinor);
    NVSDK_NGX_D3D11_DestroyParameters(capabilities);
    state.supported = !Implementation::failed(supportedResult) && supported != 0 && needsDriver == 0;
    if (!state.supported) {
        if (needsDriver) {
            state.message = "DLSS requires a newer NVIDIA graphics driver";
            if (minimumMajor) state.message += " (minimum " + std::to_string(minimumMajor) + "." +
                std::to_string(minimumMinor) + ")";
        } else {
            state.message = "NVIDIA NGX reports that DLSS is unavailable on this adapter or runtime";
        }
        NVSDK_NGX_D3D11_Shutdown1(device);
        state.initialized = false;
        return false;
    }
    state.message = "NVIDIA DLSS Super Resolution and DLAA are available";
    return true;
#else
    (void)writableAppData;
    state.message = "DLSS requires the 64-bit MSVC build with NVIDIA DLSS enabled";
    return false;
#endif
}

bool DlssDx11::optimalDimensions(DlssMode mode, unsigned outputWidth,
    unsigned outputHeight, unsigned& renderWidth, unsigned& renderHeight) {
    renderWidth = outputWidth;
    renderHeight = outputHeight;
    if (mode == DlssMode::Off) return true;
#if REVCS_HAS_NVIDIA_DLSS
    unsigned minimumWidth = 0;
    unsigned minimumHeight = 0;
    unsigned maximumWidth = 0;
    unsigned maximumHeight = 0;
    return implementation->dimensions(mode, outputWidth, outputHeight, renderWidth, renderHeight,
        minimumWidth, minimumHeight, maximumWidth, maximumHeight);
#else
    return false;
#endif
}

bool DlssDx11::configure(DlssMode mode, unsigned renderWidth, unsigned renderHeight,
    unsigned outputWidth, unsigned outputHeight, bool autoExposure) {
    auto& state = *implementation;
    if (mode == DlssMode::Off) {
        if (!releaseFeature()) return false;
        state.message = "DLSS is off";
        return true;
    }
#if REVCS_HAS_NVIDIA_DLSS
    if (!state.supported) return false;
    if (state.configurationAttempted && state.requestedMode == mode &&
        state.renderWidth == renderWidth && state.renderHeight == renderHeight &&
        state.outputWidth == outputWidth && state.outputHeight == outputHeight &&
        state.autoExposure == autoExposure) {
        if (state.draining && !state.finishGpuWork()) return false;
        if (state.activeMode != mode) {
            if (state.feature || state.parameters) state.disposeFeature();
            return false;
        }
        return state.feature != nullptr;
    }
    if (!state.disposeFeature()) return false;
    state.configurationAttempted = true;
    state.requestedMode = mode;
    state.renderWidth = renderWidth;
    state.renderHeight = renderHeight;
    state.outputWidth = outputWidth;
    state.outputHeight = outputHeight;
    state.autoExposure = autoExposure;
    unsigned optimalWidth = 0;
    unsigned optimalHeight = 0;
    unsigned minimumWidth = 0;
    unsigned minimumHeight = 0;
    unsigned maximumWidth = 0;
    unsigned maximumHeight = 0;
    if (!state.dimensions(mode, outputWidth, outputHeight, optimalWidth, optimalHeight,
        minimumWidth, minimumHeight, maximumWidth, maximumHeight)) return false;
    if (renderWidth < minimumWidth || renderWidth > maximumWidth ||
        renderHeight < minimumHeight || renderHeight > maximumHeight) {
        state.message = "The render viewport is outside the supported DLSS resolution range";
        return false;
    }
    NVSDK_NGX_Result result = NVSDK_NGX_D3D11_AllocateParameters(&state.parameters);
    if (Implementation::failed(result) || !state.parameters) {
        state.message = Implementation::failure("Allocating DLSS parameters", result);
        state.disposeFeature();
        return false;
    }
    NVSDK_NGX_DLSS_Create_Params parameters{};
    parameters.Feature.InWidth = optimalWidth;
    parameters.Feature.InHeight = optimalHeight;
    parameters.Feature.InTargetWidth = outputWidth;
    parameters.Feature.InTargetHeight = outputHeight;
    Implementation::qualityValue(mode, parameters.Feature.InPerfQualityValue);
    parameters.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR |
        NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    if (autoExposure) parameters.InFeatureCreateFlags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    parameters.InEnableOutputSubrects = true;
    state.gpuWorkPending = true;
    result = NGX_D3D11_CREATE_DLSS_EXT(state.context.Get(), &state.feature, state.parameters, &parameters);
    if (Implementation::failed(result) || !state.feature) {
        state.message = Implementation::failure("Creating DLSS", result);
        state.disposeFeature();
        return false;
    }
    state.activeMode = mode;
    state.firstEvaluation = true;
    state.message = std::string("NVIDIA DLSS / ") + DlssModeName(mode) + " ready";
    return true;
#else
    (void)renderWidth;
    (void)renderHeight;
    (void)outputWidth;
    (void)outputHeight;
    (void)autoExposure;
    return false;
#endif
}

bool DlssDx11::evaluate(const DlssFrameDx11& frame) {
#if REVCS_HAS_NVIDIA_DLSS
    auto& state = *implementation;
    if (!state.feature || !state.parameters || !state.context) return false;
    if (!std::isfinite(frame.jitterX) || !std::isfinite(frame.jitterY) ||
        std::abs(frame.jitterX) > 0.5001f || std::abs(frame.jitterY) > 0.5001f ||
        !std::isfinite(frame.preExposure) || frame.preExposure <= 0.0f ||
        !std::isfinite(frame.exposureScale) || frame.exposureScale <= 0.0f ||
        !std::isfinite(frame.frameTimeMilliseconds) || frame.frameTimeMilliseconds < 0.0f) {
        state.message = "DLSS received invalid jitter, exposure, or frame duration";
        return false;
    }
    if (frame.output == frame.color || frame.output == frame.depth || frame.output == frame.motionVectors) {
        state.message = "DLSS output must be separate from its input textures";
        return false;
    }
    if (!state.texture(frame.color, "color", frame.inputX, frame.inputY,
            state.renderWidth, state.renderHeight, D3D11_BIND_SHADER_RESOURCE) ||
        !state.texture(frame.depth, "depth", frame.inputX, frame.inputY,
            state.renderWidth, state.renderHeight, D3D11_BIND_SHADER_RESOURCE) ||
        !state.texture(frame.motionVectors, "motion vectors", frame.inputX, frame.inputY,
            state.renderWidth, state.renderHeight, D3D11_BIND_SHADER_RESOURCE, true) ||
        !state.texture(frame.output, "output", frame.outputX, frame.outputY,
            state.outputWidth, state.outputHeight, D3D11_BIND_UNORDERED_ACCESS)) return false;
    if (!state.autoExposure && !state.texture(frame.exposure, "exposure", 0, 0, 1, 1,
        D3D11_BIND_SHADER_RESOURCE)) return false;

    const bool resourcesChanged = state.pendingColor &&
        (state.pendingColor.Get() != frame.color || state.pendingDepth.Get() != frame.depth ||
         state.pendingMotion.Get() != frame.motionVectors || state.pendingOutput.Get() != frame.output ||
         state.pendingExposure.Get() != (state.autoExposure ? nullptr : frame.exposure));
    if ((state.draining || resourcesChanged) && !state.finishGpuWork()) return false;
    state.pendingColor = frame.color;
    state.pendingDepth = frame.depth;
    state.pendingMotion = frame.motionVectors;
    state.pendingOutput = frame.output;
    state.pendingExposure = state.autoExposure ? nullptr : frame.exposure;

    NVSDK_NGX_D3D11_DLSS_Eval_Params parameters{};
    parameters.Feature.pInColor = frame.color;
    parameters.Feature.pInOutput = frame.output;
    parameters.pInDepth = frame.depth;
    parameters.pInMotionVectors = frame.motionVectors;
    parameters.InJitterOffsetX = frame.jitterX;
    parameters.InJitterOffsetY = frame.jitterY;
    parameters.InMVScaleX = 1.0f;
    parameters.InMVScaleY = 1.0f;
    parameters.InRenderSubrectDimensions = {state.renderWidth, state.renderHeight};
    parameters.InColorSubrectBase = {frame.inputX, frame.inputY};
    parameters.InDepthSubrectBase = {frame.inputX, frame.inputY};
    parameters.InMVSubrectBase = {frame.inputX, frame.inputY};
    parameters.InOutputSubrectBase = {frame.outputX, frame.outputY};
    parameters.InReset = frame.reset || state.firstEvaluation ? 1 : 0;
    parameters.pInExposureTexture = state.autoExposure ? nullptr : frame.exposure;
    parameters.InPreExposure = frame.preExposure;
    parameters.InExposureScale = frame.exposureScale;
    parameters.InFrameTimeDeltaInMsec = frame.frameTimeMilliseconds;
    state.gpuWorkPending = true;
    const NVSDK_NGX_Result result = NGX_D3D11_EVALUATE_DLSS_EXT(state.context.Get(),
        state.feature, state.parameters, &parameters);
    if (Implementation::failed(result)) {
        state.activeMode = DlssMode::Off;
        state.message = Implementation::failure("Evaluating DLSS", result);
        state.disposeFeature();
        return false;
    }
    state.firstEvaluation = false;
    state.message = std::string("NVIDIA DLSS / ") + DlssModeName(state.activeMode) + " active";
    return true;
#else
    (void)frame;
    return false;
#endif
}

bool DlssDx11::releaseFeature() {
    auto& state = *implementation;
#if REVCS_HAS_NVIDIA_DLSS
    if (!state.disposeFeature()) return false;
#endif
    state.activeMode = DlssMode::Off;
    state.requestedMode = DlssMode::Off;
    state.configurationAttempted = false;
    state.renderWidth = state.renderHeight = state.outputWidth = state.outputHeight = 0;
    if (state.supported) state.message = "NVIDIA DLSS is available";
    return true;
}

bool DlssDx11::shutdown() {
    auto& state = *implementation;
    if (!releaseFeature()) return false;
#if REVCS_HAS_NVIDIA_DLSS
    if (state.initialized) {
        const NVSDK_NGX_Result result = NVSDK_NGX_D3D11_Shutdown1(state.device.Get());
        if (Implementation::failed(result)) {
            state.message = Implementation::failure("Shutting down NVIDIA NGX", result);
            return false;
        }
    }
    state.completion.Reset();
#endif
    state.initialized = false;
    state.initializationAttempted = false;
    state.supported = false;
    state.context.Reset();
    state.device.Reset();
    state.message = "DLSS is not initialized";
    return true;
}

bool DlssDx11::available() const {
    return implementation->supported;
}

DlssMode DlssDx11::mode() const {
#if REVCS_HAS_NVIDIA_DLSS
    if (!implementation->feature || implementation->draining) return DlssMode::Off;
#endif
    return implementation->activeMode;
}

const std::string& DlssDx11::status() const {
    return implementation->message;
}
