// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "DLSSNRDX11.h"
#include "DLSSNR.h"
#include "D3dCompiler.h"
#include "NRPassPlan.h"

#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <sstream>

struct DlssNrDx11::Implementation {
    template<class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    struct SharedTexture {
        ComPtr<ID3D11Texture2D> texture11;
        ComPtr<ID3D12Resource> texture12;
    };

    struct FrameSlot {
        SharedTexture color;
        SharedTexture depth;
        SharedTexture motionX, motionY;
        ComPtr<ID3D12Resource> motion;
        ComPtr<ID3D12DescriptorHeap> motionViews;
        SharedTexture output;
        std::array<ComPtr<ID3D12Resource>,MaxNeuralPasses> passOutputs;
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> commands;
        std::array<ComPtr<ID3D11Texture2D>, 5> pendingTextures;
        UINT64 processingFinished = 0;
        UINT64 outputCopied = 0;
    };

    struct SharedFence {
        ComPtr<ID3D11Fence> fence11;
        ComPtr<ID3D12Fence> fence12;
    };

    DlssNrDx12 neural;
    ComPtr<ID3D11Device> device11;
    ComPtr<ID3D11Device5> sharedDevice11;
    ComPtr<ID3D11DeviceContext> context11;
    ComPtr<ID3D11DeviceContext4> sharedContext11;
    ComPtr<ID3D11Query> completion11;
    ComPtr<ID3D12Device> device12;
    ComPtr<ID3D12CommandQueue> queue12;
    ComPtr<ID3D12RootSignature> motionRoot;
    ComPtr<ID3D12PipelineState> motionPipeline;
    SharedFence captureFence;
    SharedFence processingFence;
    std::array<FrameSlot, 3> slots;
    HMODULE direct3D12Module = nullptr;
    std::filesystem::path writableDirectory;
    std::filesystem::path runtimeDirectory;
    CNeuralRenderingSettings previousSettings;
    unsigned width = 0;
    unsigned height = 0;
    unsigned nextSlot = 0;
    unsigned passCount=0;
    UINT64 captureValue = 0;
    UINT64 processingValue = 0;
    UINT64 drainProcessingValue = 0;
    bool initializationAttempted = false;
    bool initialized = false;
    bool failed = false;
    bool needReset = true;
    bool temporaryDeferral = false;
    bool pending11 = false;
    bool pending12 = false;
    bool draining = false;
    bool drainQueryIssued = false;
    bool drainTimedOut = false;
    std::string message = "Experimental DLSS 5 neural rendering is not initialized";

    static std::string error(const char* operation, HRESULT result) {
        std::ostringstream text;
        text << operation << " failed (0x" << std::hex << std::uppercase
            << std::setw(8) << std::setfill('0') << static_cast<unsigned>(result) << ")";
        return text.str();
    }

    bool fail(const std::string& reason) {
        failed = true;
        temporaryDeferral = false;
        needReset = true;
        message = reason;
        return false;
    }

    bool check(HRESULT result, const char* operation) {
        return SUCCEEDED(result) || fail(error(operation, result));
    }

    bool waitForProcessing(UINT64 value,ULONGLONG timeout,const char* operation) {
        const ULONGLONG deadline=GetTickCount64()+timeout;
        for(;;) {
            const UINT64 completed=processingFence.fence12->GetCompletedValue();
            if(completed==(std::numeric_limits<UINT64>::max)())
                return fail(std::string(operation)+": neural rendering lost its GPU device");
            if(completed>=value)return devicesReady();
            if(GetTickCount64()>=deadline)return fail(std::string(operation)+
                " did not finish within "+std::to_string(timeout)+" ms; native rendering remains active");
            Sleep(1);
        }
    }

    bool devicesReady() {
        if (!device11 || !device12) return fail("Neural rendering has no shared graphics device");
        return check(device11->GetDeviceRemovedReason(), "Neural rendering Direct3D 11 device") &&
            check(device12->GetDeviceRemovedReason(), "Neural rendering Direct3D 12 device");
    }

    static bool windowsSupportsSharing() {
        using ReadWindowsVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
        const HMODULE module = GetModuleHandleW(L"ntdll.dll");
        const FARPROC address = module ? GetProcAddress(module, "RtlGetVersion") : nullptr;
        ReadWindowsVersion readVersion = nullptr;
        static_assert(sizeof(readVersion) == sizeof(address));
        std::memcpy(&readVersion, &address, sizeof(readVersion));
        OSVERSIONINFOW version{};
        version.dwOSVersionInfoSize = sizeof(version);
        return readVersion && readVersion(&version) == 0 && version.dwMajorVersion >= 10;
    }

    bool createFence(SharedFence& fence, const char* name) {
        HANDLE shared = nullptr;
        HRESULT result = device12->CreateFence(0, D3D12_FENCE_FLAG_SHARED,
            IID_PPV_ARGS(fence.fence12.GetAddressOf()));
        if (SUCCEEDED(result)) result = device12->CreateSharedHandle(fence.fence12.Get(),
            nullptr, GENERIC_ALL, nullptr, &shared);
        if (SUCCEEDED(result)) result = sharedDevice11->OpenSharedFence(shared,
            IID_PPV_ARGS(fence.fence11.GetAddressOf()));
        if (shared) CloseHandle(shared);
        return check(result, name);
    }

    bool formatSupported(DXGI_FORMAT format, bool unorderedAccess) {
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};
        support.Format = format;
        if (!check(device12->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support,
            sizeof(support)), "Checking neural rendering texture support")) return false;
        const UINT required = D3D12_FORMAT_SUPPORT1_TEXTURE2D | D3D12_FORMAT_SUPPORT1_SHADER_LOAD;
        if ((static_cast<UINT>(support.Support1) & required) != required ||
            (unorderedAccess && !(support.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))) {
            std::ostringstream text;
            text << "The graphics device cannot share neural rendering texture format "
                << static_cast<unsigned>(format);
            return fail(text.str());
        }
        return true;
    }

    bool createTexture(SharedTexture& texture, unsigned textureWidth, unsigned textureHeight,
        DXGI_FORMAT format, bool unorderedAccess, const char* name) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC description{};
        description.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        description.Width = textureWidth;
        description.Height = textureHeight;
        description.DepthOrArraySize = description.MipLevels = 1;
        description.Format = format;
        description.SampleDesc.Count = 1;
        description.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        description.Flags = D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
        if (unorderedAccess) description.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        HRESULT result = device12->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED,
            &description, D3D12_RESOURCE_STATE_COMMON, nullptr,
            IID_PPV_ARGS(texture.texture12.GetAddressOf()));
        HANDLE shared = nullptr;
        if (SUCCEEDED(result)) result = device12->CreateSharedHandle(texture.texture12.Get(),
            nullptr, GENERIC_ALL, nullptr, &shared);
        if (SUCCEEDED(result)) result = sharedDevice11->OpenSharedResource1(shared,
            IID_PPV_ARGS(texture.texture11.GetAddressOf()));
        if (shared) CloseHandle(shared);
        if (SUCCEEDED(result)) return true;

        const HRESULT originalResult = result;
        texture.texture11.Reset();
        texture.texture12.Reset();
        D3D11_TEXTURE2D_DESC reverseDescription{};
        reverseDescription.Width = textureWidth;
        reverseDescription.Height = textureHeight;
        reverseDescription.MipLevels = reverseDescription.ArraySize = 1;
        reverseDescription.Format = format;
        reverseDescription.SampleDesc.Count = 1;
        reverseDescription.Usage = D3D11_USAGE_DEFAULT;
        reverseDescription.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        if (unorderedAccess) reverseDescription.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
        reverseDescription.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;
        result = device11->CreateTexture2D(&reverseDescription, nullptr,
            texture.texture11.GetAddressOf());
        ComPtr<IDXGIResource1> resource;
        if (SUCCEEDED(result)) result = texture.texture11.As(&resource);
        shared = nullptr;
        if (SUCCEEDED(result)) result = resource->CreateSharedHandle(nullptr,
            DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &shared);
        if (SUCCEEDED(result)) result = device12->OpenSharedHandle(shared,
            IID_PPV_ARGS(texture.texture12.GetAddressOf()));
        if (shared) CloseHandle(shared);
        if (FAILED(result)) {
            std::ostringstream text;
            text << error(name, result) << "; the initial Direct3D 12 sharing path failed (0x"
                << std::hex << std::uppercase << static_cast<unsigned>(originalResult) << ")";
            return fail(text.str());
        }
        const auto importedDescription = texture.texture12->GetDesc();
        if (unorderedAccess && !(importedDescription.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
            return fail("The shared neural rendering output does not support GPU writes");
        return true;
    }

    bool createMotionPipeline() {
        if (motionPipeline) return true;
        // Same float32 values, same pixel units. Only scalar textures cross
        // the API boundary. The runtime still receives its original RG32F ABI.
        static constexpr char shader[] = R"HLSL(
Texture2D<float> motionX : register(t0);
Texture2D<float> motionY : register(t1);
RWTexture2D<float2> motion : register(u0);
[numthreads(8,8,1)]
void main(uint3 thread : SV_DispatchThreadID) {
    uint w,h;
    motion.GetDimensions(w,h);
    if(thread.x<w && thread.y<h) {
        int3 coord=int3(thread.xy,0);
        motion[thread.xy]=float2(motionX.Load(coord),motionY.Load(coord));
    }
}
)HLSL";
        ComPtr<ID3DBlob> code, diagnostics, signature;
        if (!check(VcsD3DCompile(shader, sizeof(shader)-1, "reVCS neural motion", nullptr,
            nullptr, "main", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0, code.GetAddressOf(), diagnostics.GetAddressOf()), "Compiling neural motion assembly")) return false;

        using Serialize = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*,D3D_ROOT_SIGNATURE_VERSION,
            ID3DBlob**,ID3DBlob**);
        const FARPROC address=GetProcAddress(direct3D12Module,"D3D12SerializeRootSignature");
        Serialize serialize=nullptr;
        static_assert(sizeof(serialize)==sizeof(address));
        std::memcpy(&serialize,&address,sizeof(serialize));
        if (!serialize) return fail("Direct3D 12 cannot create the neural motion bindings");

        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[0].NumDescriptors=2;
        ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        ranges[1].NumDescriptors=1;
        ranges[1].OffsetInDescriptorsFromTableStart=2;
        D3D12_ROOT_PARAMETER parameter{};
        parameter.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        parameter.DescriptorTable.NumDescriptorRanges=2;
        parameter.DescriptorTable.pDescriptorRanges=ranges;
        D3D12_ROOT_SIGNATURE_DESC root{};
        root.NumParameters=1;
        root.pParameters=&parameter;
        diagnostics.Reset();
        if (!check(serialize(&root,D3D_ROOT_SIGNATURE_VERSION_1,signature.GetAddressOf(),
            diagnostics.GetAddressOf()), "Preparing the neural motion bindings") ||
            !check(device12->CreateRootSignature(0,signature->GetBufferPointer(),signature->GetBufferSize(),
                IID_PPV_ARGS(motionRoot.ReleaseAndGetAddressOf())), "Creating the neural motion bindings")) return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline{};
        pipeline.pRootSignature=motionRoot.Get();
        pipeline.CS.pShaderBytecode=code->GetBufferPointer();
        pipeline.CS.BytecodeLength=code->GetBufferSize();
        return check(device12->CreateComputePipelineState(&pipeline,
            IID_PPV_ARGS(motionPipeline.ReleaseAndGetAddressOf())), "Creating neural motion assembly");
    }

    bool createMotionOutput(FrameSlot& slot,unsigned w,unsigned h) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC texture{};
        texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texture.Width=w;texture.Height=h;
        texture.DepthOrArraySize=texture.MipLevels=1;
        texture.Format=DXGI_FORMAT_R32G32_FLOAT;
        texture.SampleDesc.Count=1;
        texture.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if (!check(device12->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&texture,
            D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(slot.motion.GetAddressOf())),
            "Allocating combined neural motion")) return false;
        D3D12_DESCRIPTOR_HEAP_DESC heapViews{};
        heapViews.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapViews.NumDescriptors=3;
        heapViews.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (!check(device12->CreateDescriptorHeap(&heapViews,IID_PPV_ARGS(slot.motionViews.GetAddressOf())),
            "Allocating neural motion bindings")) return false;
        auto handle=slot.motionViews->GetCPUDescriptorHandleForHeapStart();
        const UINT stride=device12->GetDescriptorHandleIncrementSize(heapViews.Type);
        device12->CreateShaderResourceView(slot.motionX.texture12.Get(),nullptr,handle);
        handle.ptr+=stride;
        device12->CreateShaderResourceView(slot.motionY.texture12.Get(),nullptr,handle);
        handle.ptr+=stride;
        device12->CreateUnorderedAccessView(slot.motion.Get(),nullptr,nullptr,handle);
        return true;
    }

    void assembleMotion(FrameSlot& slot) {
        const std::array<D3D12_RESOURCE_BARRIER,3> input{{
            transition(slot.motionX.texture12.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
            transition(slot.motionY.texture12.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
            transition(slot.motion.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
        }};
        auto* list=slot.commands.Get();
        list->ResourceBarrier(static_cast<UINT>(input.size()),input.data());
        ID3D12DescriptorHeap* descriptorHeaps[]{slot.motionViews.Get()};
        list->SetDescriptorHeaps(1,descriptorHeaps);
        list->SetComputeRootSignature(motionRoot.Get());
        list->SetComputeRootDescriptorTable(0,slot.motionViews->GetGPUDescriptorHandleForHeapStart());
        list->SetPipelineState(motionPipeline.Get());
        list->Dispatch((width+7u)/8u,(height+7u)/8u,1);
        const std::array<D3D12_RESOURCE_BARRIER,3> output{{
            transition(slot.motionX.texture12.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON),
            transition(slot.motionY.texture12.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON),
            transition(slot.motion.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
        }};
        list->ResourceBarrier(static_cast<UINT>(output.size()),output.data());
    }

    bool drain() {
        if (!pending11 && !pending12) return true;
        draining = true;
        bool removed11 = !device11 || FAILED(device11->GetDeviceRemovedReason());
        bool removed12 = !device12 || FAILED(device12->GetDeviceRemovedReason());
        if (pending11 && !removed11 && !drainQueryIssued) {
            if (!context11 || !completion11)
                return fail("Neural rendering cannot confirm Direct3D 11 completion; its resources are retained");
            context11->End(completion11.Get());
            context11->Flush();
            drainQueryIssued = true;
        }
        if (pending12 && !removed12 && !drainProcessingValue) {
            const UINT64 value = ++processingValue;
            const HRESULT result = queue12->Signal(processingFence.fence12.Get(), value);
            if (FAILED(result)) {
                removed12 = FAILED(device12->GetDeviceRemovedReason());
                if (!removed12) return fail(error("Retiring neural rendering GPU work", result) +
                    "; its resources are retained");
            } else drainProcessingValue = value;
        }

        const ULONGLONG deadline = GetTickCount64() + (drainTimedOut ? 0u : 250u);
        for (;;) {
            removed11 = !device11 || FAILED(device11->GetDeviceRemovedReason());
            removed12 = !device12 || FAILED(device12->GetDeviceRemovedReason());
            bool complete11 = !pending11 || removed11;
            bool complete12 = !pending12 || removed12;
            if (!complete11) {
                const HRESULT result = context11->GetData(completion11.Get(), nullptr, 0,
                    D3D11_ASYNC_GETDATA_DONOTFLUSH);
                if (FAILED(result)) return fail(error("Retiring neural rendering Direct3D 11 copies", result) +
                    "; its resources are retained");
                complete11 = result == S_OK;
            }
            if (!complete12) {
                const UINT64 completed = processingFence.fence12->GetCompletedValue();
                complete12 = completed != (std::numeric_limits<UINT64>::max)() &&
                    completed >= drainProcessingValue;
            }
            if (complete11 && complete12) {
                for (auto& slot : slots) {
                    slot.pendingTextures = {};
                    slot.processingFinished = slot.outputCopied = 0;
                }
                pending11 = pending12 = draining = drainQueryIssued = drainTimedOut = false;
                drainProcessingValue = 0;
                return true;
            }
            if (GetTickCount64() >= deadline) {
                drainTimedOut = true;
                return fail("Neural rendering is waiting for its GPU work; native rendering continues and its resources are retained");
            }
            Sleep(1);
        }
    }

    bool createPassOutput(ComPtr<ID3D12Resource>& output,unsigned w,unsigned h) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC texture{};
        texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texture.Width=w;texture.Height=h;
        texture.DepthOrArraySize=texture.MipLevels=1;
        texture.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        texture.SampleDesc.Count=1;
        texture.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        return check(device12->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&texture,
            D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(output.GetAddressOf())),
            "Allocating a neural pass output");
    }

    bool allocate(unsigned textureWidth, unsigned textureHeight,unsigned passes) {
        // Retain the largest working set for this viewport. The evaluation
        // loop uses the selected count, including on the first frame after a switch.
        if (width == textureWidth && height == textureHeight && slots[0].allocator) {
            if (passes <= passCount) return true;
            if (!drain()) return false;
            if (!neural.releaseFeature()) return fail(neural.status());
            for (auto& slot : slots) {
                for (unsigned index=passCount; index<passes; ++index) {
                    if (!slot.passOutputs[index] &&
                        !createPassOutput(slot.passOutputs[index],textureWidth,textureHeight)) return false;
                }
            }
            passCount=passes;
            needReset=true;
            return true;
        }
        if (!drain()) return false;
        if (!neural.releaseFeature()) return fail(neural.status());
        if (!formatSupported(DXGI_FORMAT_R16G16B16A16_FLOAT, true) ||
            !formatSupported(DXGI_FORMAT_R32_FLOAT, false) ||
            !formatSupported(DXGI_FORMAT_R32G32_FLOAT, true) || !createMotionPipeline()) return false;
        std::array<FrameSlot, 3> replacement;
        for (auto& slot : replacement) {
            if (!createTexture(slot.color, textureWidth, textureHeight, DXGI_FORMAT_R16G16B16A16_FLOAT,
                    false, "Sharing neural rendering color") ||
                !createTexture(slot.depth, textureWidth, textureHeight, DXGI_FORMAT_R32_FLOAT,
                    false, "Sharing neural rendering depth") ||
                !createTexture(slot.motionX, textureWidth, textureHeight, DXGI_FORMAT_R32_FLOAT,
                    false, "Sharing neural horizontal motion") ||
                !createTexture(slot.motionY, textureWidth, textureHeight, DXGI_FORMAT_R32_FLOAT,
                    false, "Sharing neural vertical motion") ||
                !createMotionOutput(slot,textureWidth,textureHeight) ||
                !createTexture(slot.output, textureWidth, textureHeight, DXGI_FORMAT_R16G16B16A16_FLOAT,
                    false, "Sharing completed neural rendering output")) return false;
            for(unsigned index=0;index<passes;++index)
                if(!createPassOutput(slot.passOutputs[index],textureWidth,textureHeight))return false;
            if (!check(device12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                    IID_PPV_ARGS(slot.allocator.GetAddressOf())), "Creating neural rendering command storage") ||
                !check(device12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slot.allocator.Get(),
                    nullptr, IID_PPV_ARGS(slot.commands.GetAddressOf())), "Creating neural rendering commands") ||
                !check(slot.commands->Close(), "Closing neural rendering commands")) return false;
        }
        slots = std::move(replacement);
        width = textureWidth;
        height = textureHeight;
        passCount=passes;
        nextSlot = 0;
        needReset = true;
        return true;
    }

    bool textureCompatible(ID3D11Texture2D* texture, DXGI_FORMAT format, unsigned textureWidth,
        unsigned textureHeight, const char* name) {
        if (!texture) {
            message = std::string("Neural rendering is missing its ") + name + " texture";
            return false;
        }
        ComPtr<ID3D11Device> owner;
        texture->GetDevice(owner.GetAddressOf());
        D3D11_TEXTURE2D_DESC description{};
        texture->GetDesc(&description);
        if (owner.Get() != device11.Get() || description.Format != format ||
            description.Width != textureWidth || description.Height != textureHeight ||
            description.MipLevels != 1 || description.ArraySize != 1 ||
            description.SampleDesc.Count != 1 || description.SampleDesc.Quality != 0 ||
            description.Usage != D3D11_USAGE_DEFAULT || description.CPUAccessFlags != 0) {
            message = std::string("Neural rendering ") + name +
                " must use the specified native dimensions, float format and Direct3D 11 device";
            return false;
        }
        return true;
    }

    FrameSlot* acquireSlot() {
        const UINT64 captured = captureFence.fence12->GetCompletedValue();
        const UINT64 processed = processingFence.fence12->GetCompletedValue();
        if (captured == (std::numeric_limits<UINT64>::max)() ||
            processed == (std::numeric_limits<UINT64>::max)()) {
            fail("Neural rendering lost its shared GPU fence; native rendering is being used");
            return nullptr;
        }
        for (unsigned offset = 0; offset < slots.size(); ++offset) {
            const unsigned index = (nextSlot + offset) % static_cast<unsigned>(slots.size());
            auto& slot = slots[index];
            if (slot.processingFinished > processed || slot.outputCopied > captured) continue;
            slot.pendingTextures = {};
            slot.processingFinished = slot.outputCopied = 0;
            nextSlot = (index + 1) % static_cast<unsigned>(slots.size());
            return &slot;
        }
        needReset = true;
        temporaryDeferral = true;
        message = "Neural rendering has three GPU frames in flight; this frame uses native rendering";
        return nullptr;
    }

    static D3D12_RESOURCE_BARRIER transition(ID3D12Resource* texture,
        D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = texture;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = before;
        barrier.Transition.StateAfter = after;
        return barrier;
    }

    static CNeuralRenderingSettings normalized(const CNeuralRenderingSettings& settings) {
        auto result = settings;
        result.intensity = std::isfinite(result.intensity) ? std::clamp(result.intensity, 0.0f, 1.0f) : 0.5f;
        result.tone = std::isfinite(result.tone) ? std::clamp(result.tone, 0.0f, 1.0f) : 0.5f;
        result.structure = std::isfinite(result.structure) ? std::clamp(result.structure, 0.0f, 1.0f) : 0.5f;
        result.style = (std::min)(result.style, 2u);
        result.passes=NeuralPassCount(result.passes);
        return result;
    }

    bool settingsChanged(const CNeuralRenderingSettings& settings) const {
        return settings.passes != previousSettings.passes || settings.intensity != previousSettings.intensity || settings.tone != previousSettings.tone ||
            settings.structure != previousSettings.structure || settings.style != previousSettings.style;
    }
};

DlssNrDx11::DlssNrDx11() : implementation(std::make_unique<Implementation>()) {}

DlssNrDx11::~DlssNrDx11() {
    if (!shutdown()) {
        OutputDebugStringA("reVCS: neural rendering GPU work did not retire; its resources remain owned until process exit.\n");
        (void)implementation.release();
    }
}

bool DlssNrDx11::initialize(ID3D11Device* device, const std::filesystem::path& writableAppData,
    const std::filesystem::path& runtimeDirectory) {
    auto& state = *implementation;
    if (state.initializationAttempted && state.device11.Get() == device &&
        state.writableDirectory == writableAppData && state.runtimeDirectory == runtimeDirectory)
        return available();
    if (!shutdown()) return false;
    state.initializationAttempted = true;
    state.device11 = device;
    state.writableDirectory = writableAppData;
    state.runtimeDirectory = runtimeDirectory;
    if (!device) return state.fail("Experimental DLSS 5 neural rendering requires Direct3D 11");
    if (!Implementation::windowsSupportsSharing())
        return state.fail("Experimental DLSS 5 neural rendering requires Windows 10 or newer");
    device->GetImmediateContext(state.context11.GetAddressOf());
    if (!state.context11) return state.fail("Neural rendering could not access the Direct3D 11 immediate context");
    if (!state.check(device->QueryInterface(IID_PPV_ARGS(state.sharedDevice11.GetAddressOf())),
            "Opening Direct3D 11 shared-fence support") ||
        !state.check(state.context11.As(&state.sharedContext11), "Opening Direct3D 11 shared-fence commands"))
        return false;

    Implementation::ComPtr<IDXGIDevice> dxgiDevice;
    Implementation::ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC adapterDescription{};
    if (!state.check(device->QueryInterface(IID_PPV_ARGS(dxgiDevice.GetAddressOf())), "Reading the active graphics device") ||
        !state.check(dxgiDevice->GetAdapter(adapter.GetAddressOf()), "Reading the active graphics adapter") ||
        !state.check(adapter->GetDesc(&adapterDescription), "Reading the active graphics adapter identity")) return false;
    if (adapterDescription.VendorId != 0x10DE)
        return state.fail("Experimental DLSS 5 neural rendering requires a supported NVIDIA adapter");

    state.direct3D12Module = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!state.direct3D12Module)
        return state.fail(Implementation::error("Loading the Windows Direct3D 12 runtime",
            HRESULT_FROM_WIN32(GetLastError())));
    using CreateDevice = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    const FARPROC address = GetProcAddress(state.direct3D12Module, "D3D12CreateDevice");
    CreateDevice createDevice = nullptr;
    static_assert(sizeof(createDevice) == sizeof(address));
    std::memcpy(&createDevice, &address, sizeof(createDevice));
    if (!createDevice) return state.fail("The Windows Direct3D 12 runtime has no device creation entry point");
    if (!state.check(createDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0,
            IID_PPV_ARGS(state.device12.GetAddressOf())), "Creating the neural rendering device")) return false;
    const LUID adapter12 = state.device12->GetAdapterLuid();
    if (adapter12.HighPart != adapterDescription.AdapterLuid.HighPart ||
        adapter12.LowPart != adapterDescription.AdapterLuid.LowPart)
        return state.fail("Neural rendering could not use the same graphics adapter as reVCS");
    D3D12_COMMAND_QUEUE_DESC queueDescription{};
    queueDescription.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (!state.check(state.device12->CreateCommandQueue(&queueDescription,
            IID_PPV_ARGS(state.queue12.GetAddressOf())), "Creating the neural rendering GPU queue") ||
        !state.createFence(state.captureFence, "Sharing the neural rendering input fence") ||
        !state.createFence(state.processingFence, "Sharing the neural rendering completion fence")) return false;
    D3D11_QUERY_DESC queryDescription{};
    queryDescription.Query = D3D11_QUERY_EVENT;
    if (!state.check(device->CreateQuery(&queryDescription, state.completion11.GetAddressOf()),
            "Creating the neural rendering completion check")) return false;
    if (!state.neural.initialize(state.device12.Get(), writableAppData, runtimeDirectory))
        return state.fail(state.neural.status());
    state.initialized = true;
    state.failed = false;
    state.message = "Experimental DLSS 5 neural rendering is ready on the active graphics adapter";
    return true;
}

bool DlssNrDx11::evaluate(const DlssNrFrameDx11& frame) {
    auto& state = *implementation;
    state.temporaryDeferral = false;
    if (!frame.settings.enabled) {
        state.needReset = true;
        state.message = "Experimental DLSS 5 neural rendering is off";
        return false;
    }
    if (!available() || !state.devicesReady()) return false;
    state.needReset = state.needReset || frame.reset;
    D3D11_TEXTURE2D_DESC description{};
    if (frame.color) frame.color->GetDesc(&description);
    if (description.Width < 64 || description.Height < 32 ||
        description.Width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        description.Height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        state.needReset = true;
        state.message = "Neural rendering requires a native color texture between 64 x 32 and 16384 x 16384 pixels";
        return false;
    }
    if (!state.textureCompatible(frame.color, DXGI_FORMAT_R16G16B16A16_FLOAT,
            description.Width, description.Height, "color") ||
        !state.textureCompatible(frame.depth, DXGI_FORMAT_R32_FLOAT,
            description.Width, description.Height, "depth") ||
        !state.textureCompatible(frame.motionX, DXGI_FORMAT_R32_FLOAT,
            description.Width, description.Height, "horizontal motion") ||
        !state.textureCompatible(frame.motionY, DXGI_FORMAT_R32_FLOAT,
            description.Width, description.Height, "vertical motion") ||
        !state.textureCompatible(frame.output, DXGI_FORMAT_R16G16B16A16_FLOAT,
            description.Width, description.Height, "output")) {
        state.needReset = true;
        return false;
    }
    if (frame.output == frame.color || frame.output == frame.depth || frame.output == frame.motionX || frame.output == frame.motionY) {
        state.needReset = true;
        state.message = "Neural rendering requires a separate output texture";
        return false;
    }
    const auto settings=Implementation::normalized(frame.settings);
    if (!state.allocate(description.Width,description.Height,settings.passes)) return false;
    auto* slot = state.acquireSlot();
    if (!slot) return false;
    if (state.captureValue >= (std::numeric_limits<UINT64>::max)() - 2 ||
        state.processingValue >= (std::numeric_limits<UINT64>::max)() - 2)
        return state.fail("Neural rendering fence counters require a fresh graphics session");
    if (!state.check(slot->allocator->Reset(), "Reusing neural rendering command storage") ||
        !state.check(slot->commands->Reset(slot->allocator.Get(), nullptr), "Beginning neural rendering commands")) return false;
    const bool firstFeatureFrame=!state.neural.configured();
    if (firstFeatureFrame) {
        if (!state.neural.configure(slot->commands.Get(),state.width,state.height,state.passCount))
            return state.fail(state.neural.status());
        if (!state.check(slot->commands->Close(), "Finishing neural rendering feature creation")) return false;
        ID3D12CommandList* creationCommands[] = {slot->commands.Get()};
        state.pending12=true;
        state.queue12->ExecuteCommandLists(1,creationCommands);
        const UINT64 created=++state.processingValue;
        slot->processingFinished=created;
        if(!state.check(state.queue12->Signal(state.processingFence.fence12.Get(),created),
                "Submitting neural rendering feature creation")||
            !state.waitForProcessing(created,5000u,"Neural rendering feature creation"))return false;
        if (!state.check(slot->allocator->Reset(), "Reusing neural rendering creation storage") ||
            !state.check(slot->commands->Reset(slot->allocator.Get(), nullptr), "Beginning the first neural frame")) return false;
    }

    state.assembleMotion(*slot);
    auto* commands12=slot->commands.Get();
    const auto move=[&](ID3D12Resource* texture,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
        const auto barrier=Implementation::transition(texture,before,after);
        commands12->ResourceBarrier(1,&barrier);
    };
    constexpr auto common=D3D12_RESOURCE_STATE_COMMON;
    constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    constexpr auto write=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    constexpr auto copySource=D3D12_RESOURCE_STATE_COPY_SOURCE;
    constexpr auto copyTarget=D3D12_RESOURCE_STATE_COPY_DEST;
    auto* depth=slot->depth.texture12.Get();
    move(depth,common,read);
    DlssNrFrameDx12 neuralFrame;
    neuralFrame.depth=depth;
    neuralFrame.motionVectors=slot->motion.Get();
    neuralFrame.width=state.width;
    neuralFrame.height=state.height;
    neuralFrame.reset=state.needReset||state.settingsChanged(settings);
    neuralFrame.elapsedMilliseconds=frame.elapsedMilliseconds;
    neuralFrame.intensity=settings.intensity;
    neuralFrame.tone=settings.tone;
    neuralFrame.structure=settings.structure;
    neuralFrame.style=settings.style;

    const bool recorded=RunNeuralPasses(settings.passes,slot->color.texture12.Get(),
        [&](unsigned index,ID3D12Resource* source,ID3D12Resource*& output) {
            output=slot->passOutputs[index].Get();
            if(!output||source==output)return false;
            // Seed every output from its actual input. The SDK may leave
            // pixels untouched, and input and output must never alias.
            move(source,common,copySource);
            move(output,common,copyTarget);
            commands12->CopyResource(output,source);
            move(source,copySource,read);
            move(output,copyTarget,write);
            neuralFrame.color=source;
            neuralFrame.output=output;
            if(!state.neural.record(commands12,neuralFrame,index))return false;
            move(output,write,common);
            move(source,read,common);
            return true;
        },[&](ID3D12Resource* source) {
            // The cross-API surface is never bound as an NGX UAV.
            auto* sharedOutput=slot->output.texture12.Get();
            move(source,common,copySource);
            move(sharedOutput,common,copyTarget);
            commands12->CopyResource(sharedOutput,source);
            move(sharedOutput,copyTarget,common);
            move(source,copySource,common);
        });
    if(!recorded)return state.fail(state.neural.status());
    move(depth,read,common);
    move(slot->motion.Get(),read,common);

    if (!state.check(slot->commands->Close(), "Finishing neural rendering commands")) return false;

    slot->pendingTextures = {frame.color, frame.depth, frame.motionX, frame.motionY, frame.output};
    state.pending11 = true;
    state.context11->CopyResource(slot->color.texture11.Get(), frame.color);
    state.context11->CopyResource(slot->depth.texture11.Get(), frame.depth);
    state.context11->CopyResource(slot->motionX.texture11.Get(), frame.motionX);
    state.context11->CopyResource(slot->motionY.texture11.Get(), frame.motionY);
    const UINT64 ready = ++state.captureValue;
    slot->outputCopied = ready;
    if (!state.check(state.sharedContext11->Signal(state.captureFence.fence11.Get(), ready),
            "Submitting neural rendering input copies")) return false;
    state.context11->Flush();
    if (!state.check(state.queue12->Wait(state.captureFence.fence12.Get(), ready),
            "Waiting for neural rendering input copies")) return false;
    ID3D12CommandList* commands[] = {slot->commands.Get()};
    state.pending12 = true;
    state.queue12->ExecuteCommandLists(1, commands);
    const UINT64 finished = ++state.processingValue;
    slot->processingFinished = finished;
    if (!state.check(state.queue12->Signal(state.processingFence.fence12.Get(), finished),
            "Submitting neural rendering completion")) return false;
    // Validate startup synchronously. During playback, bound queue depth
    // by waiting only for the previous submission on the CPU. The D3D11
    // queue waits on the current result before copying it to the scene.
    const UINT64 checkpoint=firstFeatureFrame?finished:finished-1;
    if(checkpoint&&!state.waitForProcessing(checkpoint,firstFeatureFrame?5000u:250u,
        "Neural rendering evaluation"))return false;
    if (!state.check(state.sharedContext11->Wait(state.processingFence.fence11.Get(), finished),
            "Synchronizing completed neural rendering output")) return false;
    state.context11->CopyResource(frame.output, slot->output.texture11.Get());
    const UINT64 copied = ++state.captureValue;
    slot->outputCopied = copied;
    if (!state.check(state.sharedContext11->Signal(state.captureFence.fence11.Get(), copied),
            "Submitting neural rendering output completion")) return false;
    state.context11->Flush();
    if (!state.devicesReady()) return false;
    state.previousSettings = settings;
    state.needReset = false;
    state.message = std::to_string(settings.passes)+" neural "+
        (settings.passes==1?"evaluation submitted":"evaluations submitted");
    return true;
}

bool DlssNrDx11::shutdown() {
    auto& state = *implementation;
    if (!state.drain()) return false;
    if (!state.neural.shutdown()) return state.fail(state.neural.status());
    state.slots = {};
    state.completion11.Reset();
    state.captureFence = {};
    state.processingFence = {};
    state.motionPipeline.Reset();
    state.motionRoot.Reset();
    state.queue12.Reset();
    state.device12.Reset();
    state.sharedContext11.Reset();
    state.sharedDevice11.Reset();
    state.context11.Reset();
    state.device11.Reset();
    if (state.direct3D12Module) FreeLibrary(state.direct3D12Module);
    state.direct3D12Module = nullptr;
    state.width = state.height = state.nextSlot = state.passCount = 0;
    state.captureValue = state.processingValue = state.drainProcessingValue = 0;
    state.initializationAttempted = state.initialized = state.failed = false;
    state.pending11 = state.pending12 = state.draining = state.drainQueryIssued = state.drainTimedOut = false;
    state.needReset = true;
    state.temporaryDeferral = false;
    state.previousSettings = {};
    state.writableDirectory.clear();
    state.runtimeDirectory.clear();
    state.message = "Experimental DLSS 5 neural rendering is not initialized";
    return true;
}

bool DlssNrDx11::available() const {
    const auto& state = *implementation;
    return state.initialized && !state.failed && !state.draining && state.neural.available();
}

bool DlssNrDx11::retryable() const {
    return implementation->temporaryDeferral && available();
}

const std::string& DlssNrDx11::status() const {
    return implementation->message;
}
