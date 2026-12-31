// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "SceneVoice.h"
#include "src/animation/SpeechPose.h"
#include "src/media/Media.h"
#include "VagBank.h"
#include <atomic>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <cwctype>
#include <filesystem>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <objbase.h>
#endif

struct CGameAudioTicket {
    std::shared_ptr<CSceneSpeech> sceneSpeech;
    std::atomic<bool> trackSpeech{false},victorVoice{false};
    std::atomic<float> mouthOpening{0},lipRounding{0};
    std::atomic<bool> loaded{false}, finished{false}, failed{false};
    std::atomic<bool> requested{false}, cancelled{false};
    std::atomic<bool> started{false}, paused{false}, characterVoice{false};
    std::string diagnostic;
    std::atomic<float> gain{1.0f},pitch{1.0f};
    std::atomic<uint32_t> durationMilliseconds{0};
    std::atomic<uint32_t> playbackMilliseconds{0};
    std::atomic<bool> playbackPositionValid{false};
    bool looping=false;
    bool usePreviewRange=false;
    std::atomic<uint32_t> previewStartMs{0};
    uint32_t previewEndMs=0;
    bool worldReverb=false;
    uint16_t nativeFrontendEvent=0;
    uint64_t reactionSpeaker=0;
    bool grappleScream=false;
    bool infectedVocal=false;
    std::atomic<bool> positionedSound{false};
    std::atomic<float> balance{0.0f};
    eFrontendAmbience frontendAmbience=eFrontendAmbience::None;
};

class CGameAudio {
    struct Request {
        std::wstring path;
        size_t sample=0;
        bool bank=false;
        std::optional<CSeveredVoicePlayback> severedVoice;
        std::shared_ptr<CGameAudioTicket> ticket;
    };
    struct Voice {
        std::unique_ptr<CMediaFile> player;
        std::shared_ptr<CGameAudioTicket> ticket;
        bool started=false,previewRangePrepared=false;
    };
    std::atomic<bool> highVoices{false},riderEnabled{false};
    std::mutex mutex;
    std::condition_variable wake,decodeWake;
    std::deque<Request> requests;
    std::deque<Voice> readyVoices;
    std::vector<Voice> voices;
    bool stopping=false;
    std::thread worker,decoder;

    void decode() {
#ifdef _WIN32
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
#endif
        for(;;) {
            Request request;
            {
                std::unique_lock<std::mutex> lock(mutex);
                decodeWake.wait(lock,[&]{return stopping||!requests.empty();});
                if(stopping)break;
                request=std::move(requests.front());requests.pop_front();
            }
            if(request.ticket->cancelled) {
                request.ticket->finished=true;
                continue;
            }
            std::unique_ptr<CMediaFile> player;
            try {
                player=CMediaFile::gameAudioPlayer();
                std::string error;
                const auto cancelled=std::shared_ptr<std::atomic<bool>>(request.ticket,&request.ticket->cancelled);
                auto extension=std::filesystem::path(request.path).extension().wstring();
                if(request.ticket->usePreviewRange)
                    std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
                const bool rangedStream=request.ticket->usePreviewRange&&!request.bank&&extension==L".vb";
                bool loaded=request.bank?
                    player->loadSdtClip(request.path,request.sample,error,64u*1024u*1024u,
                        request.ticket->nativeFrontendEvent, request.severedVoice):
                    rangedStream?player->loadRadioStream(request.path,error,0,cancelled):
                        player->loadFromFile(request.path,error);
                // # VB rebuilds its ADPCM predictor from the stream origin on seek. Keep it on the decoder thread, away from active game voices.
                if(loaded&&rangedStream&&!request.ticket->cancelled)
                    loaded=player->configureAudioPreviewRange(
                        {request.ticket->previewStartMs.load(),request.ticket->previewEndMs},error);
                if(loaded&&!request.ticket->cancelled) {
                    player->setFrontendAmbience(request.ticket->frontendAmbience);
                    player->setSceneSpeech(request.ticket->sceneSpeech);
                    if(!player->clips().empty())request.ticket->durationMilliseconds=
                        uint32_t(std::max(0.0,player->clips().front().durationSeconds)*1000.0);
                    std::unique_lock<std::mutex> lock(mutex);
                    decodeWake.wait(lock,[&]{return stopping||readyVoices.size()<32;});
                    if(stopping||request.ticket->cancelled) {
                        request.ticket->cancelled=true;request.ticket->finished=true;
                    } else {
                        readyVoices.push_back({std::move(player),request.ticket,false,rangedStream});
                        request.ticket->loaded=true;
                    }
                    lock.unlock();wake.notify_one();
                } else {
                    request.ticket->diagnostic=error;
                    request.ticket->failed=!request.ticket->cancelled;
                    request.ticket->finished=true;
                }
            } catch(const std::exception& exception) {
                request.ticket->diagnostic=exception.what();
                request.ticket->failed=!request.ticket->cancelled;request.ticket->finished=true;
            } catch(...) {
                request.ticket->diagnostic="Audio decoding failed.";
                request.ticket->failed=!request.ticket->cancelled;request.ticket->finished=true;
            }
        }
#ifdef _WIN32
        if(SUCCEEDED(initialized))CoUninitialize();
#endif
    }

    void run() {
#ifdef _WIN32
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
#endif
        for(;;) {
            {
                std::unique_lock<std::mutex> lock(mutex);
                if(voices.empty())wake.wait(lock,[&]{return stopping||!readyVoices.empty();});
                else wake.wait_for(lock,std::chrono::milliseconds(10),[&]{return stopping||!readyVoices.empty();});
                if(stopping)break;
                while(!readyVoices.empty()) {
                    voices.push_back(std::move(readyVoices.front()));readyVoices.pop_front();
                }
            }
            decodeWake.notify_one();
            // # File reads and decoding run separately. They must not hold up pitch, gain, pause or cancellation updates on voices already playing.
            for(auto iterator=voices.begin();iterator!=voices.end();) {
                auto& voice=*iterator;
                bool remove=voice.ticket->cancelled;
                if(voice.ticket->sceneSpeech)voice.ticket->sceneSpeech->enable(
                    riderEnabled.load(std::memory_order_relaxed),highVoices.load(std::memory_order_relaxed));
                const bool rider=riderEnabled.load(std::memory_order_relaxed)&&
                    voice.ticket->victorVoice.load(std::memory_order_relaxed);
                voice.player->setRiderVoice(rider);
                voice.player->setHighSpeech(highVoices.load(std::memory_order_relaxed) &&
                    voice.ticket->characterVoice.load(std::memory_order_relaxed));
                voice.player->setPlaybackBalance(voice.ticket->positionedSound.load(std::memory_order_relaxed) ?
                    voice.ticket->balance.load(std::memory_order_relaxed) : 0.0f);
                if(!remove&&voice.ticket->requested&&!voice.ticket->paused&&!voice.started) {
                    std::string error;
                    voice.player->setPlaybackLooping(voice.ticket->looping);
                    voice.player->setPlaybackPitch(voice.ticket->pitch);
                    voice.player->setPlaybackGain(voice.ticket->gain);
                    voice.player->setPlaybackWorldReverb(voice.ticket->worldReverb);
                    voice.started=(!voice.ticket->usePreviewRange||voice.previewRangePrepared||
                        voice.player->configureAudioPreviewRange(
                            {voice.ticket->previewStartMs.load(),voice.ticket->previewEndMs},error))&&
                        !voice.ticket->cancelled&&voice.player->play(error);
                    voice.ticket->started = voice.started;
                    if (!voice.started) {
                        voice.ticket->diagnostic = error;
                        voice.ticket->failed = !voice.ticket->cancelled;
                        remove = true;
                    }
                }
                if(voice.started && !remove) {
                    voice.player->setPlaybackPaused(voice.ticket->paused);
                    voice.player->setPlaybackPitch(voice.ticket->pitch);
                    voice.player->setPlaybackGain(voice.ticket->gain);
                    uint32_t position=0;
                    if(voice.player->playbackPositionMilliseconds(position)) {
                        if(voice.ticket->trackSpeech&&!voice.ticket->paused&&!voice.player->clips().empty()) {
                            const auto& clip=voice.player->clips().front();
                            const auto pose=SpeechWindow(clip.pcm,clip.channels,clip.sampleRate,position);
                            const auto previous=voice.ticket->playbackMilliseconds.load();
                            const float elapsed=position>previous?float(position-previous):0.f;
                            const auto smooth=[elapsed](float old,float target) {
                                return old+(target-old)*(1.f-std::exp(-elapsed/(target>old?14.f:38.f)));
                            };
                            voice.ticket->mouthOpening=smooth(voice.ticket->mouthOpening,pose.opening);
                            voice.ticket->lipRounding=smooth(voice.ticket->lipRounding,pose.rounding);
                        }
                        voice.ticket->playbackMilliseconds=std::max(voice.ticket->playbackMilliseconds.load(),position);
                        voice.ticket->playbackPositionValid=true;
                    }
                    if(!voice.player->isPlaying()) {
                        const auto error=voice.player->radioPlaybackError();
                        if(!error.empty()) {voice.ticket->diagnostic=error;voice.ticket->failed=true;}
                        remove=true;
                    }
                }
                if(remove) {voice.ticket->finished=true;iterator=voices.erase(iterator);}
                else ++iterator;
            }
        }
        for(auto& voice:voices) {voice.ticket->cancelled=true;voice.ticket->finished=true;}
        voices.clear();
#ifdef _WIN32
        if(SUCCEEDED(initialized))CoUninitialize();
#endif
    }
public:
    void setRiderEnabled(bool enabled) {riderEnabled.store(enabled,std::memory_order_relaxed);}
    void setHighVoices(bool enabled) { highVoices.store(enabled,std::memory_order_relaxed); }
    CGameAudio() {
        worker=std::thread([this]{run();});
        try {decoder=std::thread([this]{decode();});}
        catch(...) {
            {std::lock_guard<std::mutex> lock(mutex);stopping=true;}
            wake.notify_all();worker.join();throw;
        }
    }
    ~CGameAudio() {
        {std::lock_guard<std::mutex> lock(mutex);stopping=true;}
        wake.notify_all();decodeWake.notify_all();
        if(decoder.joinable())decoder.join();
        if(worker.joinable())worker.join();
        for(auto& request:requests) {request.ticket->cancelled=true;request.ticket->finished=true;}
        for(auto& voice:readyVoices) {voice.ticket->cancelled=true;voice.ticket->finished=true;}
    }
    std::shared_ptr<CGameAudioTicket> submit(const std::wstring& path,size_t sample,
        bool bank,float gain,bool playImmediately,bool looping=false,bool priority=false,
        eFrontendAmbience ambience=eFrontendAmbience::None, bool worldReverb=true,
        uint16_t nativeFrontendEvent=0, std::optional<CSeveredVoicePlayback> severedVoice=std::nullopt,
        std::optional<float> initialBalance=std::nullopt,
        std::optional<CAudioPreviewRange> previewRange=std::nullopt,
        std::shared_ptr<CSceneSpeech> sceneSpeech={}) {
        auto ticket=std::make_shared<CGameAudioTicket>();
        ticket->sceneSpeech=std::move(sceneSpeech);
        ticket->gain=gain;ticket->requested=playImmediately;ticket->looping=looping;
        if(previewRange) {
            ticket->usePreviewRange=true;
            ticket->previewStartMs=previewRange->startMs;
            ticket->previewEndMs=previewRange->endMs;
        }
        ticket->frontendAmbience=ambience;
        ticket->positionedSound=severedVoice.has_value() || initialBalance.has_value();
        if(initialBalance)ticket->balance=*initialBalance;
        ticket->nativeFrontendEvent=nativeFrontendEvent;
        // # A PSP RAW file contains many VAG samples. Loading it as a standalone sound discards the selected slot and plays the first recording.
        bank = bank || PspVagBankNumber(std::filesystem::path(path)) >= 0;
        ticket->worldReverb=bank && worldReverb && ambience==eFrontendAmbience::None;
        {
            std::lock_guard<std::mutex> lock(mutex);
            for(auto it=requests.begin();it!=requests.end();) {
                if(it->ticket->cancelled) {it->ticket->finished=true;it=requests.erase(it);}
                else ++it;
            }
            if (stopping || requests.size() >= (priority?33u:32u)) {
                ticket->diagnostic = stopping ? "Audio worker is stopping." : "Audio request queue is full.";
                ticket->failed = true;
                ticket->finished = true;
                return ticket;
            }
            if(priority)requests.push_front({path,sample,bank,std::move(severedVoice),ticket});
            else requests.push_back({path,sample,bank,std::move(severedVoice),ticket});
        }
        decodeWake.notify_one();return ticket;
    }
};
