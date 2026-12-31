// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if defined(__has_include)
#if __has_include(<xaudio2redist/xaudio2redist.h>)
#include <xaudio2redist/xaudio2redist.h>
#define REVCS_HAS_XAUDIO2_OUTPUT 1
#define REVCS_HAS_XAUDIO2_REDIST 1
#endif
#endif
#ifndef REVCS_HAS_XAUDIO2_OUTPUT
#if defined(_WIN32_WINNT) && _WIN32_WINNT >= 0x0602
#include <xaudio2.h>
#define REVCS_HAS_XAUDIO2_OUTPUT 1
#else
#define REVCS_HAS_XAUDIO2_OUTPUT 0
#endif
#endif
#include "AudioMixer.h"
#include <objbase.h>
#include "src/platform/windows/AudioSession.h"
#include <deque>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <string>
#include <memory>
#include <mutex>

#if REVCS_HAS_XAUDIO2_OUTPUT
#include "src/platform/windows/RadioXapo.h"
class CAudioDevice {
public:
    ~CAudioDevice() {
        if(master)master->DestroyVoice();
        if(engine)engine->Release();
    }
    static std::shared_ptr<CAudioDevice> acquire(std::string& error) {
        static std::mutex mutex;
        static std::weak_ptr<CAudioDevice> active;
        std::lock_guard<std::mutex> lock(mutex);
        if(auto device=active.lock())return device;
        // # COM is per-thread; media inspection and streaming can enter here outside the game-audio worker. Keep it initialized for that thread.
        struct Apartment {
            HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
        };
        thread_local Apartment apartment;
        if(FAILED(apartment.result)&&apartment.result!=RPC_E_CHANGED_MODE) {
            error="Windows audio COM initialization failed ("+std::to_string(uint32_t(apartment.result))+").";
            return {};
        }
        auto device=std::make_shared<CAudioDevice>();
        // # Keep the optional redistributable loaded until process exit: its worker threads can still be running after the last voice is closed.
        static HMODULE module=[]() {
            HMODULE loaded=nullptr;
#ifdef REVCS_HAS_XAUDIO2_REDIST
            loaded=LoadLibraryW(L"xaudio2_9redist.dll");
#endif
            if(!loaded)loaded=LoadLibraryW(L"xaudio2_9.dll");
            if(!loaded)loaded=LoadLibraryW(L"xaudio2_8.dll");
            return loaded;
        }();
        if(!module) {error="Windows XAudio2 could not be loaded.";return {};}
        using Create=HRESULT (WINAPI*)(IXAudio2**,UINT32,XAUDIO2_PROCESSOR);
        const auto create=reinterpret_cast<Create>(GetProcAddress(module,"XAudio2Create"));
        HRESULT result=create?create(&device->engine,0,XAUDIO2_DEFAULT_PROCESSOR):E_NOINTERFACE;
        if(SUCCEEDED(result))result=device->engine->CreateMasteringVoice(&device->master);
        if(SUCCEEDED(result))result=device->engine->StartEngine();
        if(FAILED(result)) {
            error="Windows audio device initialization failed ("+std::to_string(uint32_t(result))+").";
            return {};
        }
        active=device;return device;
    }
    IXAudio2* engine=nullptr;
private:
    IXAudio2MasteringVoice* master=nullptr;
};
#endif

class CAudioOutput {
public:
    ~CAudioOutput() { close(); }
    CAudioOutput() = default;
    CAudioOutput(const CAudioOutput&) = delete;
    CAudioOutput& operator=(const CAudioOutput&) = delete;

    bool open(uint32_t sampleRate, uint16_t channels, std::string& error,
        const CExteriorRadioControl* exterior=nullptr,
        const std::shared_ptr<CSceneSpeech>& scene={},uint32_t startMs=0) {
        close();
        if(!sampleRate||(channels!=1&&channels!=2)) {
            error="Audio output requires mono or stereo PCM with a nonzero sample rate.";return false;
        }
        std::string mixerError;
        mixer=CAudioMixer::acquire(mixerError);
        if(mixer) {
            mixedVoice=mixer->add(sampleRate,channels,exterior);
            if(scene) {
                auto processor=std::make_unique<CSceneVoice>(scene,48000,startMs);
                std::lock_guard<std::mutex> lock(mixer->mutex);
                mixedVoice->sceneVoice=std::move(processor);
            }
            rate=sampleRate;
            error.clear();return true;
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        std::string deviceError;
        device=CAudioDevice::acquire(deviceError);
        sourceChannels=channels;
        WAVEFORMATEX format{};
        format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=channels;
        format.nSamplesPerSec=sampleRate;format.wBitsPerSample=16;
        format.nBlockAlign=WORD(channels*sizeof(int16_t));
        format.nAvgBytesPerSec=sampleRate*format.nBlockAlign;
        CAudioXapo* effect=nullptr;
        if(device&&scene)effect=new (std::nothrow) CSceneXapo(scene,channels,startMs);
        else if(device&&exterior)effect=new (std::nothrow) CRadioXapo(*exterior);
        if(device&&(scene||exterior)&&!effect) {error="Could not allocate the source audio effect.";return false;}
        XAUDIO2_EFFECT_DESCRIPTOR descriptor{effect,TRUE,scene?UINT32(channels):2u};
        XAUDIO2_EFFECT_CHAIN chain{1, &descriptor};
        const HRESULT result=device?device->engine->CreateSourceVoice(&voice,&format,0,2.0f,
            nullptr,nullptr,effect?&chain:nullptr):E_FAIL;
        if (effect) effect->Release();
        if(FAILED(result)) {
            if(device)deviceError="Windows XAudio2 source initialization failed ("+std::to_string(uint32_t(result))+").";
            device.reset();
            error="SDL audio output: "+mixerError+"; XAudio2: "+deviceError;
            return false;
        }
        rate=sampleRate;
        error.clear();return true;
#else
        error="SDL audio output: "+mixerError;
        return false;
#endif
    }
    const char* backendName() const {
        if(mixer)return mixer->backendName();
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice)return "XAudio2";
#endif
        return "none";
    }
    bool submit(const void* data, uint32_t bytes, bool loop=false,
        uint32_t loopStartFrame=0,uint32_t loopEndFrame=0) {
        if(!data||!bytes)return false;
        if(mixer) {
            std::lock_guard<std::mutex> lock(mixer->mutex);
            const uint32_t frameBytes=mixedVoice->channels*sizeof(int16_t);
            if(bytes%frameBytes)return false;
            const uint32_t frames=bytes/frameBytes;
            if(loopEndFrame&&(loopStartFrame>=loopEndFrame||loopEndFrame>frames))return false;
            mixedVoice->buffers.push_back({static_cast<const int16_t*>(data),frames,loop,
                loopStartFrame,loopEndFrame});return true;
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(!voice)return false;
        XAUDIO2_BUFFER buffer{};
        buffer.AudioBytes=bytes;buffer.pAudioData=static_cast<const BYTE*>(data);
        buffer.LoopCount=loop?XAUDIO2_LOOP_INFINITE:0;
        if(loop&&loopEndFrame>loopStartFrame) {
            buffer.LoopBegin=loopStartFrame;
            buffer.LoopLength=loopEndFrame-loopStartFrame;
        }
        return SUCCEEDED(voice->SubmitSourceBuffer(&buffer));
#else
        return false;
#endif
    }
    bool pause(bool value) {
        bool succeeded=false;
        if(mixer) {
            std::lock_guard<std::mutex> lock(mixer->mutex);
            mixedVoice->paused=value;succeeded=true;
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        else succeeded=voice&&SUCCEEDED(value?voice->Stop():voice->Start());
#endif
#ifdef _WIN32
        // # A new Windows session can become visible only after playback starts. Retry the bounded startup recovery without holding the callback lock.
        if(succeeded&&!value)WindowsAudio::recoverOutputSessionOnce(backendName());
#endif
        return succeeded;
    }
    void gain(float value) {
        value=std::isfinite(value)?std::clamp(value,0.0f,1.0f):0.0f;
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice)voice->SetVolume(value);
#endif
        if(mixer){std::lock_guard<std::mutex> lock(mixer->mutex);mixedVoice->gain=value;}
    }
    void balance(float value) {
        const auto channels=CAudioMixer::balanceGains(value);
        if(mixer) {
            std::lock_guard<std::mutex> lock(mixer->mutex);
            mixedVoice->channelGains=channels;
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice && sourceChannels==2)voice->SetChannelVolumes(2,channels.data());
#endif
    }
    void worldReverb(bool enabled) {
        if(mixer) {
            std::lock_guard<std::mutex> lock(mixer->mutex);
            mixedVoice->worldReverb=enabled;
        }
    }
    void setRiderVoice(bool enabled) {
        if(mixer) {
            auto effect=enabled?std::make_unique<CRiderVoice>(48000):nullptr;
            std::lock_guard<std::mutex> lock(mixer->mutex);
            mixedVoice->riderVoice.swap(effect);
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice) {
            riderVoice.store(enabled,std::memory_order_release);
            if(enabled)attachSpeech();
        }
#endif
    }
    void setHighSpeech(bool enabled) {
        if (mixer) {
            auto effect = enabled ? std::make_unique<CSpeechPitch>() : nullptr;
            std::lock_guard<std::mutex> lock(mixer->mutex);
            mixedVoice->speechPitch.swap(effect);
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        if (voice) {
            highSpeech.store(enabled,std::memory_order_release);
            if(enabled)attachSpeech();
        }
#endif
    }
    void pitch(float value) {
        value=std::isfinite(value)?std::clamp(value,0.5f,2.0f):1.0f;
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice)voice->SetFrequencyRatio(value);
#endif
        if(mixer){std::lock_guard<std::mutex> lock(mixer->mutex);mixedVoice->pitch=value;}
    }
    uint32_t queued() const {
        if(mixer){std::lock_guard<std::mutex> lock(mixer->mutex);return uint32_t(mixedVoice->buffers.size());}
#if REVCS_HAS_XAUDIO2_OUTPUT
        XAUDIO2_VOICE_STATE state{};
        if(voice)voice->GetState(&state);
        return state.BuffersQueued;
#else
        return 0;
#endif
    }
    uint32_t milliseconds() const {
        if(mixer) {
            std::lock_guard<std::mutex> lock(mixer->mutex);
            return uint32_t(std::min(mixedVoice->played*1000/rate,double(UINT32_MAX)));
        }
#if REVCS_HAS_XAUDIO2_OUTPUT
        XAUDIO2_VOICE_STATE state{};
        if(voice)voice->GetState(&state);
        return rate?uint32_t(std::min<uint64_t>(state.SamplesPlayed*1000/rate,UINT32_MAX)):0;
#else
        return 0;
#endif
    }
    void close() {
        if(mixer){mixer->remove(mixedVoice);mixedVoice.reset();mixer.reset();}
#if REVCS_HAS_XAUDIO2_OUTPUT
        if(voice) {voice->DestroyVoice();voice=nullptr;}
        speechAttached=false;highSpeech=false;riderVoice=false;
        device.reset();
#endif
        rate=0;
    }
private:
    std::shared_ptr<CAudioMixer> mixer;
    std::shared_ptr<CAudioMixer::Voice> mixedVoice;
#if REVCS_HAS_XAUDIO2_OUTPUT
    std::shared_ptr<CAudioDevice> device;
    IXAudio2SourceVoice* voice=nullptr;
    std::atomic<bool> highSpeech{false},riderVoice{false};
    void attachSpeech() {
        if(speechAttached)return;
        auto* effect=new (std::nothrow) CVoiceXapo(highSpeech,riderVoice,sourceChannels);
        if(!effect)return;
        XAUDIO2_EFFECT_DESCRIPTOR descriptor{effect,TRUE,sourceChannels};
        XAUDIO2_EFFECT_CHAIN chain{1,&descriptor};
        speechAttached=SUCCEEDED(voice->SetEffectChain(&chain));
        effect->Release();
    }
    bool speechAttached=false;
    uint16_t sourceChannels=0;
#endif
    uint32_t rate=0;
};
#endif
