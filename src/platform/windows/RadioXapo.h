// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/audio/SceneVoice.h"

#include "src/audio/radio/ExteriorRadioDsp.h"
#include "src/audio/SpeechPitch.h"
#include "src/audio/RiderVoice.h"
#include <xapo.h>
#include <atomic>
#include <cstring>
#include <memory>
#include <new>

// # Invoked by XAudio2 when the queued source samples actually reach the device.
class CAudioXapo : public IXAPO {
public:
    CAudioXapo(UINT32 outputChannels, bool preserveChannels = false) :
        outputChannels(outputChannels), preserveChannels(preserveChannels) {}
    virtual ~CAudioXapo() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (!IsEqualGUID(id, __uuidof(IUnknown)) && !IsEqualGUID(id, __uuidof(IXAPO))) return E_NOINTERFACE;
        *object = static_cast<IXAPO*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetRegistrationProperties(XAPO_REGISTRATION_PROPERTIES** properties) override {
        if (!properties) return E_POINTER;
        auto* result = static_cast<XAPO_REGISTRATION_PROPERTIES*>(CoTaskMemAlloc(sizeof(XAPO_REGISTRATION_PROPERTIES)));
        *properties = result;
        if (!result) return E_OUTOFMEMORY;
        *result = {};
        result->clsid = {0x051cc13a,0xf5a4,0x448f,{0x95,0x0a,0x09,0xa8,0x46,0xd8,0xe2,0x61}};
        constexpr wchar_t name[] = L"reVCS source audio";
        std::memcpy(result->FriendlyName, name, sizeof(name));
        result->MajorVersion = 1;
        result->Flags = XAPO_FLAG_FRAMERATE_MUST_MATCH | XAPO_FLAG_BITSPERSAMPLE_MUST_MATCH | XAPO_FLAG_BUFFERCOUNT_MUST_MATCH;
        result->MinInputBufferCount = result->MaxInputBufferCount = 1;
        result->MinOutputBufferCount = result->MaxOutputBufferCount = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsInputFormatSupported(const WAVEFORMATEX* output, const WAVEFORMATEX* input,
        WAVEFORMATEX** suggested) override { return formats(input, output, suggested); }
    HRESULT STDMETHODCALLTYPE IsOutputFormatSupported(const WAVEFORMATEX* input, const WAVEFORMATEX* output,
        WAVEFORMATEX** suggested) override { return formats(input, output, suggested); }
    HRESULT STDMETHODCALLTYPE Initialize(const void*, UINT32 bytes) override { return bytes ? E_INVALIDARG : S_OK; }
    HRESULT STDMETHODCALLTYPE LockForProcess(UINT32 inputs, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* input,
        UINT32 outputs, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* output) override {
        if (inputs != 1 || outputs != 1 || !input || !output || !input->pFormat || !output->pFormat ||
            FAILED(formats(input->pFormat, output->pFormat, nullptr))) return E_INVALIDARG;
        channels = input->pFormat->nChannels;
        sampleRate = input->pFormat->nSamplesPerSec;
        return prepare();
    }
    UINT32 STDMETHODCALLTYPE CalcInputFrames(UINT32 frames) override { return frames; }
    UINT32 STDMETHODCALLTYPE CalcOutputFrames(UINT32 frames) override { return frames; }

private:
    static bool floatingPoint(const WAVEFORMATEX& format) {
        if (format.wBitsPerSample != 32 || !format.nSamplesPerSec) return false;
        if (format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
        if (format.wFormatTag != WAVE_FORMAT_EXTENSIBLE || format.cbSize < 22) return false;
        const auto& extended = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format);
        constexpr GUID floating{3,0,0x0010,{0x80,0x00,0,0xaa,0,0x38,0x9b,0x71}};
        return IsEqualGUID(extended.SubFormat, floating);
    }
    HRESULT formats(const WAVEFORMATEX* input, const WAVEFORMATEX* output, WAVEFORMATEX** suggested) {
        if (suggested) *suggested = nullptr;
        if ((input && (!floatingPoint(*input) || (input->nChannels != 1 && input->nChannels != 2))) ||
            (output && (!floatingPoint(*output) || output->nChannels != outputChannels)) ||
            (preserveChannels && input && input->nChannels != outputChannels) ||
            (input && output && input->nSamplesPerSec != output->nSamplesPerSec)) return E_INVALIDARG;
        return S_OK;
    }
    std::atomic<ULONG> references{1};
    UINT32 outputChannels;
    bool preserveChannels;
protected:
    UINT32 channels = 2;
    UINT32 sampleRate = 48000;
    virtual HRESULT prepare() = 0;
};

class CRadioXapo final : public CAudioXapo {
public:
    explicit CRadioXapo(const CExteriorRadioControl& control) :
        CAudioXapo(2), control(control) {}
    void STDMETHODCALLTYPE Reset() override { if (dsp) dsp->reset(); }
    void STDMETHODCALLTYPE UnlockForProcess() override { dsp.reset(); }
    void STDMETHODCALLTYPE Process(UINT32, const XAPO_PROCESS_BUFFER_PARAMETERS* input,
        UINT32, XAPO_PROCESS_BUFFER_PARAMETERS* output, BOOL enabled) override {
        const auto mix = enabled ? control.load() : CExteriorRadioMix{};
        dsp->setMix(mix);
        const bool silent = input->BufferFlags == XAPO_BUFFER_SILENT;
        output->ValidFrameCount = input->ValidFrameCount;
        output->BufferFlags = silent && !mix.active ? XAPO_BUFFER_SILENT : XAPO_BUFFER_VALID;
        if (output->BufferFlags == XAPO_BUFFER_SILENT) return;
        const auto* src = static_cast<const float*>(input->pBuffer);
        auto* dst = static_cast<float*>(output->pBuffer);
        for (UINT32 frame = 0; frame < input->ValidFrameCount; ++frame) {
            const float left = silent ? 0.0f : src[frame * channels];
            const float right = silent ? 0.0f : src[frame * channels + channels - 1];
            const auto stereo = dsp->process(left, right);
            dst[frame * 2] = stereo[0];
            dst[frame * 2 + 1] = stereo[1];
        }
    }
private:
    HRESULT prepare() override {
        try { dsp = std::make_unique<CExteriorRadioDsp>(sampleRate); }
        catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
        return S_OK;
    }
    const CExteriorRadioControl& control;
    std::unique_ptr<CExteriorRadioDsp> dsp;
};

class CSceneXapo final : public CAudioXapo {
    CSceneVoice effect;
    uint32_t start;
    HRESULT prepare() override { Reset();return S_OK; }
public:
    CSceneXapo(const std::shared_ptr<CSceneSpeech>& speech,UINT32 count,uint32_t offset):
        CAudioXapo(count,true),effect(speech,48000,offset),start(offset) {}
    void STDMETHODCALLTYPE Reset() override { effect.reset(sampleRate,start); }
    void STDMETHODCALLTYPE UnlockForProcess() override { Reset(); }
    void STDMETHODCALLTYPE Process(UINT32,const XAPO_PROCESS_BUFFER_PARAMETERS* input,
        UINT32,XAPO_PROCESS_BUFFER_PARAMETERS* output,BOOL enabled) override {
        const bool silent=input->BufferFlags==XAPO_BUFFER_SILENT;
        const auto* src=static_cast<const float*>(input->pBuffer);
        auto* dst=static_cast<float*>(output->pBuffer);
        output->ValidFrameCount=input->ValidFrameCount;
        output->BufferFlags=XAPO_BUFFER_VALID;
        for(UINT32 frame=0;frame<input->ValidFrameCount;++frame) {
            const size_t offset=size_t(frame)*channels;
            const float a=silent?0.f:src[offset],b=silent?0.f:src[offset+channels-1];
            float left=a,right=b;
            effect.process(left,right);
            dst[offset]=enabled?left:a;
            if(channels==2)dst[offset+1]=enabled?right:b;
        }
    }
};

class CVoiceXapo final : public CAudioXapo {
public:
    CVoiceXapo(const std::atomic<bool>& raised, const std::atomic<bool>& rider, UINT32 outputChannels) :
        CAudioXapo(outputChannels,true), raised(raised), rider(rider) {}
    void STDMETHODCALLTYPE Reset() override { dsp.reset(); layers.reset(sampleRate); wasRider=false; }
    void STDMETHODCALLTYPE UnlockForProcess() override { Reset(); }
    void STDMETHODCALLTYPE Process(UINT32, const XAPO_PROCESS_BUFFER_PARAMETERS* input,
        UINT32, XAPO_PROCESS_BUFFER_PARAMETERS* output, BOOL enabled) override {
        const bool active = enabled && rider.load(std::memory_order_acquire);
        if(active!=wasRider) {layers.reset(sampleRate);wasRider=active;}
        const bool high = enabled && raised.load(std::memory_order_acquire);
        const bool silent = input->BufferFlags == XAPO_BUFFER_SILENT;
        output->ValidFrameCount = input->ValidFrameCount;
        output->BufferFlags = silent && !active && !high ? XAPO_BUFFER_SILENT : XAPO_BUFFER_VALID;
        if (output->BufferFlags == XAPO_BUFFER_SILENT) { dsp.reset(); return; }
        const auto* src = static_cast<const float*>(input->pBuffer);
        auto* dst = static_cast<float*>(output->pBuffer);
        for (UINT32 frame = 0; frame < input->ValidFrameCount; ++frame) {
            const size_t offset = size_t(frame) * channels;
            float left = silent ? 0.0f : src[offset];
            float right = silent ? 0.0f : src[offset + channels - 1];
            dsp.process(left,right,sampleRate,high);
            if(active)layers.process(left,right);
            dst[offset] = left;
            if (channels == 2) dst[offset + 1] = right;
        }
    }
private:
    HRESULT prepare() override { Reset(); return S_OK; }
    const std::atomic<bool>& raised;
    const std::atomic<bool>& rider;
    CRiderVoice layers;
    bool wasRider=false;
    CSpeechPitch dsp;
};
