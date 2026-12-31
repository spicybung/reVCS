// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AudioManager.h"
#include "src/audio/radio/RadioPosition.h"
#include "UserTracks.h"
#include "src/audio/FrontendAmbience.h"
#include "src/audio/NativeHallReverb.h"
#include "src/audio/SpeechSpeaker.h"
#include "GameSession.h"
#include "src/audio/radio/RadioVb.h"
#include "src/audio/radio/RadioStations.h"
#include "src/audio/NativeAudio.h"
#include "src/audio/MissionAudioState.h"
#include "src/audio/WaterCannonAudio.h"
#include "src/audio/PoliceHeliAudio.h"
#include "src/audio/CharacterSpeechHost.h"
#include "src/audio/GrappleAudio.h"
#include "src/control/ScriptSound.h"
#include "src/audio/ResprayFrontend.h"
#include "src/audio/ResprayDoor.h"
#include "src/audio/PedContactAudio.h"
#include "src/audio/MeleeContactSound.h"
#include "src/audio/CarjackImpactAudio.h"
#include "src/audio/DismembermentAudio.h"
#include "src/audio/SeveredVoice.h"
#include "src/audio/VehicleDoorAudio.h"
#include "src/audio/VehicleTyreAudio.h"
#include "src/audio/radio/VehicleRadio.h"
#include "src/media/Media.h"
#include "src/audio/AudioLoop.h"
#include "src/audio/Sdt.h"
#include "src/audio/VagBank.h"
#ifdef REVCS_HAS_COMPRESSED_AUDIO
#include "src/audio/CompressedAudioStream.h"
#endif
#include <SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <condition_variable>
#include <cstring>
#include <fstream>
#include <set>
#include <mutex>
#include <numeric>
#include <thread>

namespace {
constexpr uint32_t nativeMixRate = 32000;

uint32_t outputRateForMode(eAudioMode mode) {
    return nativeMixRate;
}

CVector audioListener(const CLinuxSession& session) {
    {
        if(session.camera.initialized)return session.camera.eye;
        if(session.environment.camera.active&&session.environment.camera.positionSet)
            return {session.environment.camera.x,session.environment.camera.y,session.environment.camera.z};
    }
    return session.playerPosition;
}

float audioDistance(const CLinuxSession& session,const CVector& point) {
    const auto listener=audioListener(session);
    const float x=point.x-listener.x,y=point.y-listener.y,z=point.z-listener.z;
    return VcsAudioDistance(x,y,z);
}

float audioBalance(const CLinuxSession& session,const CVector& position) {
    if(!session.camera.initialized)return 0;
    const auto listener=audioListener(session);
    return VcsSeveredVoice::pan(position.x-listener.x,position.y-listener.y,
        session.camera.target.x-session.camera.eye.x,session.camera.target.y-session.camera.eye.y);
}

std::string audioName(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return char(std::tolower(character));
    });
    return value;
}
std::string audioStreamKey(const std::string& value) {
    std::string key;
    for (unsigned char character : value)
        if (std::isalnum(character)) key.push_back(char(std::tolower(character)));
    return key;
}
SDL_AudioStream* createNativePcmConverter(SDL_AudioFormat sourceFormat,
    Uint8 sourceChannels,int sourceFrequency,uint32_t outputRate) {
    // # SDL2 initializes shared conversion tables during the first stream creation.
    static std::mutex constructionMutex;
    std::lock_guard<std::mutex> lock(constructionMutex);
    return SDL_NewAudioStream(sourceFormat,sourceChannels,sourceFrequency,
        AUDIO_S16SYS,2,int(outputRate));
}
}

// # The decoder workers feed bounded stereo PCM queues. One SDL device mixes radio, native cutscene voice and the eight real SCM mission audio slots.
struct CLinuxAudio::Stream {
    struct Source {
        std::filesystem::path path;
        double offset = 0;
        bool loop = false;
        size_t bankSlot = 0;
        eFrontendAmbience ambience = eFrontendAmbience::None;
        uint16_t frontendEvent = 0;
        std::optional<CSeveredVoicePlayback> parts;
        size_t maximumWaveBytes = 16u * 1024u * 1024u;
    } request;
    uint32_t outputRate = nativeMixRate;
    std::atomic<uint32_t> queueRate{nativeMixRate};
    static constexpr size_t queueCapacity = 16384;
    static constexpr size_t queueTarget = 8192;
    std::array<int16_t, queueCapacity> queue{};
    std::atomic<uint64_t> readPosition{0}, writePosition{0}, consumedSamples{0};
    std::thread worker;
    SDL_AudioDeviceID device = 0;
    std::atomic<bool> cancelled{false}, requested{false}, paused{false};
    std::atomic<bool> loaded{false}, started{false}, finished{false}, failed{false}, exhausted{false};
    std::atomic<uint32_t> durationMilliseconds{0};
    std::atomic<float> gain{1}, pitch{1};
    uint8_t effectPriority=0;
    CSoundEvent severedVoice{eSound::DismembermentScream};
    std::atomic<float> stereoBalance{0};
    uint64_t reactionSpeaker=0;
    bool grappleScream=false;
    double samplePhase = 0;
    std::atomic<uint64_t> milliseconds{0}, baseMilliseconds{0};
    std::atomic<uint32_t> underruns{0}, peakQueuedBytes{0};
    std::condition_variable wake;
    std::mutex waitMutex;
    mutable std::mutex statusMutex;
    std::string diagnostic;

    ~Stream() { stop(); }
    bool playing() const {
        return started && requested && !paused && !cancelled && !finished && !failed;
    }
    void status(std::string text) {
        std::lock_guard<std::mutex> lock(statusMutex);
        diagnostic = std::move(text);
    }
    std::string status() const {
        std::lock_guard<std::mutex> lock(statusMutex);
        return diagnostic;
    }
    void stop() {
        cancelled = true;
        requested = false;
        wake.notify_all();
        if (worker.joinable()) worker.join();
        reactionSpeaker=0;
        grappleScream=false;
    }
    void controls(bool play, bool pause, float volume) {
        requested = play;
        paused = pause;
        gain = std::clamp(volume, 0.0f, 1.0f);
        wake.notify_all();
    }
    void start(const std::filesystem::path& path, double offset = 0, bool loop = false, size_t bankSlot = 0,
        eFrontendAmbience ambience=eFrontendAmbience::None, uint16_t nativeFrontendEvent=0,
        const CSoundEvent* severed=nullptr,float balance=0,
        std::optional<CSeveredVoicePlayback> parts={},
        size_t maximumWaveBytes = 16u * 1024u * 1024u) {
        stop();
        // # A callback already in progress must finish before queue cursors reset.
        if (device) SDL_LockAudioDevice(device);
        cancelled = false;
        loaded = false;
        started = false;
        finished = false;
        failed = false;
        exhausted = false;
        milliseconds = baseMilliseconds = consumedSamples = 0;
        readPosition = writePosition = 0;
        samplePhase = 0;
        severedVoice=severed?*severed:CSoundEvent(eSound::DismembermentScream);
        stereoBalance=balance;
        pitch = 1;
        effectPriority = 0;
        underruns = 0;
        peakQueuedBytes = 0;
        durationMilliseconds = 0;
        queueRate = outputRate;
        if (device) SDL_UnlockAudioDevice(device);
        request = {path,offset,loop,bankSlot,ambience,nativeFrontendEvent,std::move(parts),maximumWaveBytes};
        launchWorker(false);
    }
    // # The output device is closed while changing rate. Preserve live controls and the consumed clock, excluding samples queued ahead by the old worker.
    void setOutputRate(uint32_t rate) {
        if (rate == outputRate) return;
        const bool restart = worker.joinable() && !cancelled && !failed && !finished;
        if (restart) {
            cancelled = true;
            wake.notify_all();
            worker.join();
        }
        outputRate = rate;
        if (!restart) return;
        const bool resume = started;
        if (resume) request.offset = double(milliseconds.load()) / 1000.0;
        if (resume && !request.loop && milliseconds >= durationMilliseconds) {
            finished = true;
            return;
        }
        cancelled = false;
        loaded = false;
        exhausted = false;
        failed = false;
        baseMilliseconds = milliseconds.load();
        readPosition = writePosition = consumedSamples = 0;
        queueRate = rate;
        samplePhase = 0;
        launchWorker(resume);
    }
    void launchWorker(bool resume) {
        status("Loading " + request.path.filename().string());
        try {
            worker = std::thread(&Stream::decode, this, request.path, request.offset, request.loop, request.bankSlot,
                request.ambience, request.frontendEvent, request.parts, resume, request.maximumWaveBytes);
        } catch (const std::exception& exception) {
            failed = true;
            status("Could not start audio playback: " + std::string(exception.what()));
        }
    }
    void decode(std::filesystem::path path, double offset, bool loop, size_t bankSlot,
        eFrontendAmbience ambience, uint16_t nativeFrontendEvent,std::optional<CSeveredVoicePlayback> parts,
        bool resume, size_t maximumWaveBytes) {
        const auto fail = [&](const std::string& error) { failed = true; status(error); };
        try {
            CRadioVb decoder;
#ifdef REVCS_HAS_COMPRESSED_AUDIO
            CCompressedAudioStream compressedDecoder;
            std::vector<int16_t> compressedSamples;
            std::vector<int16_t> compressedChunk;
            size_t compressedPosition=0;
            size_t compressedChunkSamples=0;
            uint64_t compressedFrames=0;
            uint64_t loopFirstFrame=0,loopEndFrame=0,streamFrame=0;
            bool compressedEof=false;
#endif
            CMediaClip clip;
            std::unique_ptr<SDL_AudioStream, decltype(&SDL_FreeAudioStream)> converter(nullptr, SDL_FreeAudioStream);
            std::unique_ptr<Uint8, decltype(&SDL_FreeWAV)> wave(nullptr, SDL_FreeWAV);
            const Uint8* source = nullptr;
            size_t sourceBytes = 0, sourcePosition = 0, sourceFrameBytes = 0;
            size_t loopStartByte = 0, loopEndByte = 0;
            uint64_t convertedSamples = 0, targetSamples = 0;
            uint32_t sourceRate = 0;
            std::vector<Uint8> padding;
            std::vector<Uint8> loopChunk;
            bool padded = false;
            bool flushed = false;
            const auto extension = audioName(path.extension().string());
            bool vb = extension == ".vb";
            bool compressed=false;
            std::string error;
#ifdef REVCS_HAS_COMPRESSED_AUDIO
            compressed=extension==".at3"||extension==".aa3"||extension==".oma"||
                extension==".mp3"||extension==".ogg"||extension==".flac";
#endif
            double duration = 0;
            if (vb) {
                if (!decoder.open(path, error)) { fail(error); return; }
                duration = decoder.duration();
                // # The fallback VB decoder produces fixed-rate stereo directly.
                queueRate = nativeMixRate;
#ifdef REVCS_HAS_COMPRESSED_AUDIO
            } else if(compressed) {
                if(!compressedDecoder.open(path,error,[this] {return cancelled.load();})) {
                    if(!cancelled)fail(error);
                    return;
                }
                duration=compressedDecoder.duration();
                sourceRate=compressedDecoder.rate();
                sourceFrameBytes=sizeof(int16_t)*compressedDecoder.channelCount();
                // # Integral output-frame refills avoid cumulative SDL2 rounding drift.
                const uint32_t period=sourceRate/std::gcd(sourceRate,outputRate);
                compressedChunkSamples=size_t(period)*std::max(1u,1024u/period)*compressedDecoder.channelCount();
                compressedChunk.reserve(compressedChunkSamples);
                converter.reset(createNativePcmConverter(AUDIO_S16SYS,
                    Uint8(compressedDecoder.channelCount()),int(sourceRate),outputRate));
                if(!converter) {fail("Could not prepare streaming audio: "+std::string(SDL_GetError()));return;}
                padding.assign(sourceFrameBytes*1024,0);
                targetSamples=UINT64_MAX;
#endif
            } else {
                SDL_AudioSpec sourceFormat{};
                const auto readBank=[&](const std::filesystem::path& bank,size_t slot,
                    CMediaClip& target,uint32_t* originalRate=nullptr) {
                    if(bank.empty())return false;
                    return audioName(bank.extension().string())==".raw"?
                        VcsLoadVagBankPcm(bank,slot,target,error):VcsLoadSdtPcm(bank,slot,target,error);
                };
                if(parts) {
                    if(parts->hasVoice && !readBank(path,bankSlot,clip))clip={};
                    CMediaClip box;
                    uint32_t originalRate=0;
                    const bool hasBox=readBank(parts->boxBank,parts->boxSlot,box,&originalRate);
                    if(hasBox && parts->boxRate)
                        box.sampleRate=BankPlaybackRate(parts->boxRate,box.sampleRate,originalRate);
                    VcsSeveredVoice::compose(clip,hasBox?&box:nullptr,parts->highVoice,1,parts->boxGain);
                } else if (extension == ".sdt" || extension == ".raw") {
                    CRespraySourceRates rates;
                    const auto loadSlot = [&](size_t slot, CMediaClip& target) {
                        uint32_t originalRate=0;
                        const bool ready=readBank(path,slot,target,&originalRate);
                        if(ready&&originalRate)rates.record(bankSlot,slot,originalRate);
                        return ready;
                    };
                    if (!VcsLoadResprayFrontend(nativeFrontendEvent, bankSlot, clip, loadSlot, error, rates)) {
                        fail(error);
                        return;
                    }
                } else if (extension == ".vag") {
                    std::ifstream input(path, std::ios::binary | std::ios::ate);
                    const auto length = input ? input.tellg() : std::streampos(-1);
                    if (length <= 0 || uint64_t(length) > 4u * 1024u * 1024u) {
                        fail("The mission VAG audio file is empty, unreadable or too large to play."); return;
                    }
                    std::vector<uint8_t> bytes(static_cast<size_t>(length));
                    input.seekg(0);
                    if (!input.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())) ||
                        !DecodeVagPcm(bytes, 0, bytes.size(), 0, clip, error)) {
                        fail(error.empty() ? "Could not read mission VAG." : error); return;
                    }
                } else if (extension == ".wav") {
                    SDL_RWops* file = SDL_RWFromFile(path.u8string().c_str(), "rb");
                    const Sint64 length = file ? SDL_RWsize(file) : -1;
                    if (!file || length <= 0 || uint64_t(length) > maximumWaveBytes) {
                        if (file) SDL_RWclose(file);
                        fail("The mission WAV audio file is empty, unreadable or too large to play."); return;
                    }
                    Uint8* bytes = nullptr;
                    Uint32 lengthBytes = 0;
                    if (!SDL_LoadWAV_RW(file, 1, &sourceFormat, &bytes, &lengthBytes)) {
                        fail("Could not read the mission WAV audio file: " + std::string(SDL_GetError())); return;
                    }
                    wave.reset(bytes);
                    source = bytes;
                    sourceBytes = lengthBytes;
                } else {
                    fail("Unsupported mission audio file: " + extension); return;
                }
                if (!wave) {
                    sourceFormat.format = AUDIO_S16SYS;
                    sourceFormat.channels = Uint8(clip.channels);
                    sourceFormat.freq = int(clip.sampleRate);
                    source = reinterpret_cast<const Uint8*>(clip.pcm.data());
                    sourceBytes = clip.pcm.size() * sizeof(int16_t);
                }
                sourceFrameBytes = size_t(SDL_AUDIO_BITSIZE(sourceFormat.format) / 8) * sourceFormat.channels;
                if (!sourceFrameBytes || sourceFormat.freq <= 0 || !sourceBytes || sourceBytes % sourceFrameBytes) {
                    fail("The mission audio file has invalid sound settings."); return;
                }
                duration = double(sourceBytes / sourceFrameBytes) / sourceFormat.freq;
                sourceRate = uint32_t(sourceFormat.freq);
                const auto region=AudioLoopRegion(sourceBytes/sourceFrameBytes,
                    clip.loopStartFrame,clip.loopEndFrame,loop);
                loopStartByte=region.firstFrame*sourceFrameBytes;
                loopEndByte=region.endFrame*sourceFrameBytes;
                padding.assign(sourceFrameBytes * 1024, sourceFormat.silence);
                if(loop)loopChunk.resize(sourceFrameBytes*1024);
                converter.reset(createNativePcmConverter(sourceFormat.format,
                    sourceFormat.channels,sourceFormat.freq,outputRate));
                if (!converter) { fail("Could not prepare the audio for playback: " + std::string(SDL_GetError())); return; }
            }
            if (!(duration > 0) || !std::isfinite(duration)) { fail("The audio file contains no playable sound."); return; }
            durationMilliseconds = uint32_t(std::min(std::ceil(duration * 1000), double(UINT32_MAX)));
            std::vector<int16_t> samples;
            size_t samplePosition = 0;
            bool eof = false;
            bool announced = false;
            bool ambienceTailSent = false;
            CFrontendEcho echo(outputRate,2,ambience);
            double startSeconds = std::fmod(std::max(offset, 0.0), duration);
            if (loop && !vb && !compressed && resume) {
                const double start = double(loopStartByte/sourceFrameBytes)/sourceRate;
                const double end = double(loopEndByte/sourceFrameBytes)/sourceRate;
                if (offset >= end) startSeconds = start + std::fmod(offset - start, end - start);
            }
#ifdef REVCS_HAS_COMPRESSED_AUDIO
            if (loopEndFrame) {
                streamFrame = uint64_t(std::max(0.0,offset)*sourceRate);
                if (streamFrame >= loopEndFrame)
                    streamFrame = loopFirstFrame + (streamFrame-loopFirstFrame)%(loopEndFrame-loopFirstFrame);
                startSeconds = double(streamFrame)/sourceRate;
            }
#endif
            if (!resume) baseMilliseconds = uint64_t(startSeconds * 1000.0);
            milliseconds = baseMilliseconds.load();
            if (vb && offset > 0 && !decoder.seek(offset, samples, error,
                [this] { return cancelled.load(); })) { if (!cancelled) fail(error); return; }
#ifdef REVCS_HAS_COMPRESSED_AUDIO
            if(compressed&&offset>0&&!compressedDecoder.seek(startSeconds,error)) {
                if(!cancelled)fail(error);
                return;
            }
#endif
            if (!vb&&!compressed) {
                sourcePosition = std::min(sourceBytes,
                    size_t(startSeconds / duration * double(sourceBytes / sourceFrameBytes)) * sourceFrameBytes);
                targetSamples = ((uint64_t((sourceBytes - sourcePosition) / sourceFrameBytes) * outputRate +
                    sourceRate / 2u) / sourceRate) * 2u;
            }
            const auto readSamples = [&]() {
                if (vb) {
                    if (!decoder.read(samples, eof, error)) return false;
                    if (eof && loop) { eof = false; return decoder.seek(0, samples, error); }
                    return true;
                }
                if (!loop && convertedSamples == targetSamples) {
                    samples.clear(); eof = true; return true;
                }
#ifdef REVCS_HAS_COMPRESSED_AUDIO
                if(compressed) {
                    while(SDL_AudioStreamAvailable(converter.get())==0) {
                        if(!compressedEof) {
                            compressedChunk.clear();
                            while(compressedChunk.size()<compressedChunkSamples) {
                                if(compressedPosition==compressedSamples.size()) {
                                    if(loopEndFrame&&streamFrame==loopEndFrame) {
                                        if(!compressedDecoder.seek(double(loopFirstFrame)/sourceRate,error))return false;
                                        streamFrame=loopFirstFrame;
                                    }
                                    bool ended=false;
                                    if(!compressedDecoder.read(compressedSamples,ended,error))return false;
                                    compressedPosition=0;
                                    if(ended) {
                                        if(loop) {
                                            if(!compressedDecoder.seek(double(loopFirstFrame)/sourceRate,error))return false;
                                            streamFrame=loopFirstFrame;
                                            continue;
                                        }
                                        compressedEof=true;
                                        targetSamples=((compressedFrames*outputRate+sourceRate/2u)/sourceRate)*2u;
                                        break;
                                    }
                                    if(loopEndFrame) {
                                        const size_t channels=compressedDecoder.channelCount();
                                        const uint64_t frames=std::min<uint64_t>(compressedSamples.size()/channels,
                                            loopEndFrame-streamFrame);
                                        compressedSamples.resize(size_t(frames)*channels);
                                        streamFrame+=frames;
                                    }
                                    compressedFrames+=compressedSamples.size()/compressedDecoder.channelCount();
                                }
                                const size_t count=std::min(compressedSamples.size()-compressedPosition,
                                    compressedChunkSamples-compressedChunk.size());
                                compressedChunk.insert(compressedChunk.end(),
                                    compressedSamples.begin()+compressedPosition,
                                    compressedSamples.begin()+compressedPosition+count);
                                compressedPosition+=count;
                            }
                            if(!compressedChunk.empty()&&SDL_AudioStreamPut(converter.get(),compressedChunk.data(),
                                    int(compressedChunk.size()*sizeof(int16_t)))<0) {
                                error=SDL_GetError();return false;
                            }
                            if(convertedSamples==targetSamples) {samples.clear();eof=true;return true;}
                        } else if(!padded) {
                            if(SDL_AudioStreamPut(converter.get(),padding.data(),int(padding.size()))<0) {
                                error=SDL_GetError();return false;
                            }
                            padded=true;
                        } else if(!flushed) {
                            if(SDL_AudioStreamFlush(converter.get())<0) {error=SDL_GetError();return false;}
                            flushed=true;
                        } else {error="The streaming audio resampler ended before the source duration.";return false;}
                    }
                    samples.resize(size_t(std::min<uint64_t>(2048,targetSamples-convertedSamples)));
                    const int bytes=SDL_AudioStreamGet(converter.get(),samples.data(),int(samples.size()*sizeof(int16_t)));
                    if(bytes<0) {error=SDL_GetError();return false;}
                    samples.resize(size_t(bytes)/sizeof(int16_t));
                    convertedSamples+=samples.size();
                    return true;
                }
#endif
                // # Feed only a small native chunk at a time. Converted PCM never grows with clip length and remains owned by this refill worker.
                while (SDL_AudioStreamAvailable(converter.get()) == 0) {
                    if(loop) {
                        size_t filled=0;
                        while(filled<loopChunk.size()) {
                            if(sourcePosition>=loopEndByte)
                                sourcePosition=loopStartByte+(sourcePosition-loopEndByte)%(loopEndByte-loopStartByte);
                            const size_t bytes=std::min(loopEndByte-sourcePosition,loopChunk.size()-filled);
                            std::memcpy(loopChunk.data()+filled,source+sourcePosition,bytes);
                            filled+=bytes;sourcePosition+=bytes;
                        }
                        if(SDL_AudioStreamPut(converter.get(),loopChunk.data(),int(loopChunk.size()))<0) {
                            error=SDL_GetError();return false;
                        }
                        continue;
                    }
                    if (sourcePosition < sourceBytes) {
                        const size_t bytes = std::min(sourceBytes - sourcePosition, sourceFrameBytes * 1024);
                        if (SDL_AudioStreamPut(converter.get(), source + sourcePosition, int(bytes)) < 0) {
                            error = SDL_GetError(); return false;
                        }
                        sourcePosition += bytes;
                    } else if (!padded) {
                        if (SDL_AudioStreamPut(converter.get(), padding.data(), int(padding.size())) < 0) {
                            error = SDL_GetError(); return false;
                        }
                        padded = true;
                    } else if (!flushed) {
                        if (SDL_AudioStreamFlush(converter.get()) < 0) { error = SDL_GetError(); return false; }
                        flushed = true;
                    } else { error = "Could not prepare the complete audio file for playback."; return false; }
                }
                samples.resize(loop?2048:size_t(std::min<uint64_t>(2048, targetSamples - convertedSamples)));
                const int bytes = SDL_AudioStreamGet(converter.get(), samples.data(), int(samples.size() * sizeof(int16_t)));
                if (bytes < 0) { error = SDL_GetError(); return false; }
                samples.resize(size_t(bytes) / sizeof(int16_t));
                convertedSamples += samples.size();
                return true;
            };
            while (!cancelled && !failed) {
                uint64_t queued = writePosition.load() - readPosition.load(std::memory_order_acquire);
                while (!cancelled && !eof && queued < queueTarget) {
                    if (samplePosition == samples.size()) {
                        if (!readSamples()) { fail(error); break; }
                        samplePosition = 0;
                        if(eof&&ambience==eFrontendAmbience::Menu&&!ambienceTailSent&&!loop) {
                            samples.assign(CFrontendEcho::menuTailFrames(outputRate)*2,0);
                            ambienceTailSent=true;eof=false;
                        }
                        if (eof) { exhausted = true; break; }
                        echo.process(samples.data(),samples.size());
                    }
                    const size_t count = std::min({size_t(2048), samples.size() - samplePosition,
                        queueTarget - size_t(queued)});
                    const uint64_t write = writePosition.load(std::memory_order_relaxed);
                    for (size_t sample = 0; sample < count; ++sample)
                        queue[size_t(write + sample) % queueCapacity] = samples[samplePosition + sample];
                    samplePosition += count;
                    writePosition.store(write + count, std::memory_order_release);
                    queued = write + count - readPosition.load(std::memory_order_acquire);
                    const uint32_t bytes = uint32_t(queued * sizeof(int16_t));
                    if (bytes > peakQueuedBytes) peakQueuedBytes = bytes;
                    if (count) loaded = true;
                }
                if (started && !announced) {
                    status("Playing " + path.filename().string());
                    announced = true;
                }
                if (finished) { status("Finished " + path.filename().string()); break; }
                std::unique_lock<std::mutex> lock(waitMutex);
                wake.wait_for(lock, std::chrono::milliseconds(10));
            }
        } catch (const std::exception& exception) {
            fail("Audio playback failed: " + std::string(exception.what()));
        }
    }
    bool musicChannel=false;
    std::atomic<bool> worldReverb{true};
    void mix(int16_t* destination, size_t count,float groupGain=1.0f,float* wet=nullptr) {
        if (cancelled || !requested || paused || failed || finished) return;
        const uint64_t read = readPosition.load(std::memory_order_relaxed);
        const uint64_t write = writePosition.load(std::memory_order_acquire);
        const size_t available = size_t(write - read) / 2;
        const size_t requestedFrames=count/2;
        const uint32_t pcmRate = queueRate.load(std::memory_order_relaxed);
        const double rate = std::clamp(double(pitch.load()), 0.25, 4.0) * pcmRate / outputRate;
        const float volume = gain.load()*groupGain;
        const float balance=stereoBalance.load(std::memory_order_relaxed);
        const float leftGain=balance>0?volume*std::sqrt(1.0f-balance):volume;
        const float rightGain=balance<0?volume*std::sqrt(1.0f+balance):volume;
        double position = samplePhase;
        size_t mixedFrames = 0;
        while (mixedFrames < requestedFrames && size_t(position) < available) {
            const size_t frame = size_t(position);
            const size_t next = std::min(frame + 1, available - 1);
            const float blend = float(position - double(frame));
            std::array<float,2> stereo;
            for (size_t channel = 0; channel < 2; ++channel) {
                const float first = queue[size_t(read + frame * 2 + channel) % queueCapacity];
                const float second = queue[size_t(read + next * 2 + channel) % queueCapacity];
                stereo[channel] = first + (second - first) * blend;
            }
            for (size_t channel = 0; channel < 2; ++channel) {
                const float sample=stereo[channel]*(channel?rightGain:leftGain);
                if(wet)wet[mixedFrames * 2 + channel] += sample / 32768.0f;
                const int value = destination[mixedFrames * 2 + channel] +
                    int(std::lround(sample));
                destination[mixedFrames * 2 + channel] = int16_t(std::clamp(value, -32768, 32767));
            }
            ++mixedFrames;
            position += rate;
        }
        const size_t consumedFrames = std::min(size_t(position), available);
        const size_t consumed = consumedFrames * 2;
        samplePhase = consumedFrames == available ? 0 : position - double(consumedFrames);
        if (consumed) {
            readPosition.store(read + consumed, std::memory_order_release);
            consumedSamples += consumed;
            milliseconds = baseMilliseconds.load() + consumedSamples.load() * 1000u / (pcmRate * 2u);
            started = true;
        }
        if (mixedFrames < requestedFrames && started && !exhausted) ++underruns;
        if (exhausted && read + consumed == write && started) finished = true;
    }
};

struct CLinuxAudio::Output {
    CResprayMotors resprayMotors;
    static constexpr size_t fixedStreamCount = 2 + 8 + 3 * 8 + 4 + 4;
    static constexpr size_t continuousStreamCount = 250;
    std::array<Stream*, fixedStreamCount + continuousStreamCount> streams{};
    SDL_AudioDeviceID device = 0;
    std::atomic<int> musicVolume{127},effectsVolume{127};
    std::atomic<eAudioMode> selectedMode{eAudioMode::Ps2};
    uint32_t outputRate = nativeMixRate;
    CAudioProcessor audioProcessor{outputRate};
    CNativeHallReverb hallReverb{outputRate};
    std::atomic<int> requestedHallArea{0};
    int activeHallArea=0;
    std::vector<int16_t> generatedSamples;
    uint32_t generatedRate = 0;
    double generatedPosition = 0;
    std::atomic_bool generatedActive{false};
    bool attempted = false;
    std::string error;
    Output(Stream& voiceStream, Stream& radioStream) {
        streams[0] = &radioStream;
        streams[1] = &voiceStream;
    }
    ~Output() { close(); }
    void disconnect() {
        if (device) SDL_CloseAudioDevice(device);
        device = 0;
        for (auto* stream : streams) if (stream) stream->device = 0;
        attempted = false;
        error.clear();
    }
    void close() {
        disconnect();
        generatedActive.store(false, std::memory_order_release);
        generatedSamples.clear();
        generatedRate = 0;
        generatedPosition = 0;
        audioProcessor = CAudioProcessor{outputRate};
        hallReverb.reset();
        activeHallArea=0;
        requestedHallArea.store(0,std::memory_order_relaxed);
    }
    static void callback(void* context, Uint8* bytes, int length) {
        auto& output = *static_cast<Output*>(context);
        std::fill(bytes, bytes + length, Uint8(0));
        const size_t samples = size_t(length) / sizeof(int16_t);
        auto* destination = reinterpret_cast<int16_t*>(bytes);
        const float music=float(output.musicVolume.load(std::memory_order_relaxed))/127;
        const float effects=float(output.effectsVolume.load(std::memory_order_relaxed))/127;
        const int hallArea=output.requestedHallArea.load(std::memory_order_relaxed);
        if(hallArea!=output.activeHallArea) {
            output.hallReverb.reset();
            output.activeHallArea=hallArea;
        }
        constexpr size_t chunkFrames=512;
        std::array<float,chunkFrames*2> wet{};
        for(size_t offset=0;offset<samples;offset+=chunkFrames*2) {
            const size_t chunk=std::min(chunkFrames*2,samples-offset);
            std::fill(wet.begin(),wet.begin()+chunk,0.0f);
            for (auto* stream : output.streams) {
                if (!stream) continue;
                stream->mix(destination + offset, chunk,
                    stream->musicChannel ? music : effects,
                    hallArea && stream->worldReverb.load(std::memory_order_relaxed) &&
                        !stream->musicChannel ? wet.data() : nullptr);
            }
            if(hallArea)for(size_t frame=0;frame<chunk/2;++frame) {
                const auto echo=output.hallReverb.process(wet[frame*2],wet[frame*2+1]);
                for(size_t channel=0;channel<2;++channel) {
                    const size_t sample=offset+frame*2+channel;
                    const int value=int(destination[sample])+int(std::lround(echo[channel]*0.2f*32768.0f));
                    destination[sample]=int16_t(std::clamp(value,-32768,32767));
                }
            }
        }
        output.mixGeneratedVoice(destination, samples / 2,effects);
        output.audioProcessor.process(destination,samples/2,
            output.selectedMode.load(std::memory_order_relaxed));
    }
    void mixGeneratedVoice(int16_t* destination, size_t frames,float gain) {
        if (!generatedActive.load(std::memory_order_relaxed) || generatedSamples.empty()) return;
        const double step = double(generatedRate) / outputRate;
        for (size_t frame = 0; frame < frames; ++frame) {
            const size_t position = size_t(generatedPosition);
            if (position >= generatedSamples.size()) {
                generatedActive.store(false, std::memory_order_release);
                break;
            }
            const size_t next = std::min(position + 1, generatedSamples.size() - 1);
            const double fraction = generatedPosition - double(position);
            const double sample = double(generatedSamples[position]) +
                (double(generatedSamples[next]) - double(generatedSamples[position])) * fraction;
            const int value = int(std::lround(sample*gain));
            for (size_t channel = 0; channel < 2; ++channel) {
                const int mixed = int(destination[frame * 2 + channel]) + value;
                destination[frame * 2 + channel] = int16_t(std::clamp(mixed, -32768, 32767));
            }
            generatedPosition += step;
        }
    }
    size_t attachContinuous(Stream& stream) {
        if (device) SDL_LockAudioDevice(device);
        size_t slot = fixedStreamCount;
        while (slot < streams.size() && streams[slot]) ++slot;
        if (slot < streams.size()) {
            stream.outputRate = outputRate;
            stream.device = device;
            streams[slot] = &stream;
        }
        if (device) SDL_UnlockAudioDevice(device);
        return slot;
    }
    void detachContinuous(size_t slot) {
        if (slot < fixedStreamCount || slot >= streams.size()) return;
        if (device) SDL_LockAudioDevice(device);
        if (streams[slot]) streams[slot]->device = 0;
        streams[slot] = nullptr;
        if (device) SDL_UnlockAudioDevice(device);
    }
    bool open() {
        if (attempted) return device != 0;
        attempted = true;
        if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
            error = "Could not start the sound system: " + std::string(SDL_GetError());
            return false;
        }
        SDL_AudioSpec format{};
        format.freq = int(outputRate);
        format.format = AUDIO_S16SYS;
        format.channels = 2;
        format.samples = 1024;
        format.callback = &Output::callback;
        format.userdata = this;
        device = SDL_OpenAudioDevice(nullptr, 0, &format, nullptr, 0);
        if (!device) {
            error = "Could not open the sound device: " + std::string(SDL_GetError());
            return false;
        }
        for (auto* stream : streams) if (stream) stream->device = device;
        SDL_PauseAudioDevice(device, 0);
        return true;
    }
};

struct CLinuxAudio::VehicleVoice {
    std::array<std::unique_ptr<Stream>,8> layers;
    int vehicle = -1;
    int32_t scriptHandle = -1;
    size_t model = SIZE_MAX;
    bool playerVehicle = false;
    uint32_t accelerationGear = UINT32_MAX;
    float retryAt = 0;
    CVcsBoboAudioState bobo;

    VehicleVoice() {
        for (auto& layer : layers) layer = std::make_unique<Stream>();
    }
    void stop() {
        for (auto& layer : layers) layer->stop();
        vehicle = -1;
        scriptHandle = -1;
        accelerationGear = UINT32_MAX;
        bobo={};
    }
};

struct CLinuxAudio::ContinuousVoice {
    Stream stream;
    uint16_t id = 0;
    size_t outputSlot = SIZE_MAX;
    std::wstring bankPath;
    size_t sampleSlot = 0;
    int32_t vehicleHandle = -1;
};

struct CLinuxAudio::CharacterVoice {
    CCharacterSpeechState state;
    std::unique_ptr<Stream> stream;
    size_t outputSlot=SIZE_MAX;
    int speaker=-1,sample=-1;
    uint32_t starts=0;

    bool acquireStream(Output& output) {
        if(stream)return true;
        auto candidate=std::make_unique<Stream>();
        const size_t slot=output.attachContinuous(*candidate);
        if(slot>=output.streams.size())return false;
        outputSlot=slot;
        stream=std::move(candidate);
        return true;
    }
    void releaseStream(Output& output) {
        output.detachContinuous(outputSlot);
        outputSlot=SIZE_MAX;
        stream.reset();
        state.pendingAudioSample=-1;
    }
};

struct CLinuxAudio::WeaponLoopVoice {
    Stream stream;
    CWeaponLoopAudioState state;
    size_t outputSlot=SIZE_MAX;
};

CLinuxAudio::CLinuxAudio()
    : voice(std::make_unique<Stream>()), radio(std::make_unique<Stream>()),
      scriptMusic(std::make_unique<Stream>()), missionTune(std::make_unique<Stream>()),
      frontendVoice(std::make_unique<Stream>()), news(std::make_unique<Stream>()),
      output(std::make_unique<Output>(*voice, *radio)), catalog(std::make_shared<CNativeAudioCatalog>()) {
    for (size_t index = 0; index < missionStreams.size(); ++index) {
        missionStreams[index] = std::make_unique<Stream>();
        output->streams[index + 2] = missionStreams[index].get();
    }
    radio->musicChannel=scriptMusic->musicChannel=missionTune->musicChannel=true;
    voice->worldReverb=false;radio->worldReverb=false;scriptMusic->worldReverb=false;
    missionTune->worldReverb = frontendVoice->worldReverb = false;
    news->musicChannel = true;
    news->worldReverb = false;
    size_t outputSlot = 2 + missionStreams.size();
    for (auto& voice : vehicleVoices) {
        voice = std::make_unique<VehicleVoice>();
        for (auto& layer : voice->layers) output->streams[outputSlot++] = layer.get();
    }
    for (auto& stream : effectStreams) {
        stream = std::make_unique<Stream>();
        output->streams[outputSlot++] = stream.get();
    }
    output->streams[outputSlot++] = scriptMusic.get();
    output->streams[outputSlot++] = missionTune.get();
    output->streams[outputSlot++] = frontendVoice.get();
    output->streams[outputSlot++] = news.get();
    missionSerials.fill(UINT64_MAX);
}
CLinuxAudio::~CLinuxAudio() {
    stop();
    output.reset();
}

bool CLinuxAudio::isPlaying() const { return enabled && voice->playing(); }
bool CLinuxAudio::radioIsPlaying() const { return enabled && (news->playing() || radio->playing()); }
bool CLinuxAudio::musicStreamIsPlaying(int32_t stream) const {
    if (newsStream == stream && news->playing()) return true;
    if (missionTuneStream == stream && missionTune->playing()) return true;
    if (scriptMusicStream == stream && scriptMusic->playing()) return true;
    return radioChannel == stream && radio->playing();
}
uint64_t CLinuxAudio::scriptMusicPositionMilliseconds() const {
    return scriptMusicStream>=0?scriptMusic->milliseconds.load():0;
}
bool CLinuxAudio::vehicleIsPlaying() const {
    if (!enabled) return false;
    for (const auto& voice : vehicleVoices)
        for (const auto& layer : voice->layers) if (layer->playing()) return true;
    return false;
}
bool CLinuxAudio::vehicleHornIsPlaying() const {
    if (!enabled) return false;
    for (const auto& voice : vehicleVoices) if (voice->layers[5]->playing()) return true;
    return false;
}
bool CLinuxAudio::waterCannonSoundIsPlaying(size_t index) const {
    return enabled&&index<waterCannonVoices.size()&&waterCannonVoices[index]&&
        waterCannonVoices[index]->stream.playing();
}
float CLinuxAudio::waterCannonSoundGain(size_t index) const {
    return index<waterCannonVoices.size()&&waterCannonVoices[index]?
        waterCannonVoices[index]->stream.gain.load():0.0f;
}
float CLinuxAudio::waterCannonSoundPitch(size_t index) const {
    return index<waterCannonVoices.size()&&waterCannonVoices[index]?
        waterCannonVoices[index]->stream.pitch.load():0.0f;
}
bool CLinuxAudio::policeHeliSoundIsPlaying(int32_t slot) const {
    const auto voice=policeHeliVoices.find(slot);
    return enabled&&voice!=policeHeliVoices.end()&&voice->second->stream.playing();
}
float CLinuxAudio::policeHeliSoundGain(int32_t slot) const {
    const auto voice=policeHeliVoices.find(slot);
    return voice==policeHeliVoices.end()?0.0f:voice->second->stream.gain.load();
}
size_t CLinuxAudio::continuousSoundCount() const { return continuousVoices.size(); }
bool CLinuxAudio::continuousSoundIsPlaying(int32_t handle) const {
    const auto voice = continuousVoices.find(handle);
    return enabled && voice != continuousVoices.end() && voice->second->stream.playing();
}
uint64_t CLinuxAudio::continuousSoundPlaybackMilliseconds(int32_t handle) const {
    const auto voice = continuousVoices.find(handle);
    return voice != continuousVoices.end() ? voice->second->stream.milliseconds.load() : 0;
}
float CLinuxAudio::continuousSoundGain(int32_t handle) const {
    const auto voice = continuousVoices.find(handle);
    return voice != continuousVoices.end() ? voice->second->stream.gain.load() : 0;
}
bool CLinuxAudio::characterSpeechIsPlaying(int speaker) const {
    for(const auto& entry:characterVoices)
        if(entry.second->speaker==speaker)return enabled&&entry.second->stream&&entry.second->stream->playing();
    return false;
}
int CLinuxAudio::characterSpeechSample(int speaker) const {
    for(const auto& entry:characterVoices)if(entry.second->speaker==speaker)return entry.second->sample;
    return -1;
}
uint32_t CLinuxAudio::characterSpeechStartCount(int speaker) const {
    for(const auto& entry:characterVoices)if(entry.second->speaker==speaker)return entry.second->starts;
    return 0;
}
uint64_t CLinuxAudio::playbackMilliseconds() const { return voice->milliseconds; }
uint64_t CLinuxAudio::radioPlaybackMilliseconds() const { return radio->milliseconds; }
uint32_t CLinuxAudio::underrunCount() const {
    uint32_t count = voice->underruns + radio->underruns;
    for (const auto& stream : missionStreams) count += stream->underruns;
    for (const auto& voice : continuousVoices) count += voice.second->stream.underruns;
    return count;
}
uint32_t CLinuxAudio::maximumQueuedBytes() const {
    uint32_t bytes = std::max(voice->peakQueuedBytes.load(), radio->peakQueuedBytes.load());
    for (const auto& stream : missionStreams) bytes = std::max(bytes, stream->peakQueuedBytes.load());
    for (const auto& voice : continuousVoices)
        bytes = std::max(bytes, voice.second->stream.peakQueuedBytes.load());
    return bytes;
}

std::string CLinuxAudio::status() const {
    std::string text = voice->status();
    if (enabled && output->attempted && !output->device && !output->error.empty() &&
        missionDiagnostic != output->error) {
        if (!text.empty()) text += " | ";
        text += output->error;
    }
    const auto music = radio->status();
    if (!music.empty()) { if (!text.empty()) text += " | "; text += music; }
    if (newsStream >= 0) {
        if (!text.empty()) text += " | ";
        text += "Radio news: " + news->status();
    }
    const auto tuneStatus = missionTune->status();
    if (missionTuneStream >= 0 && !tuneStatus.empty()) {
        if (!text.empty()) text += " | ";
        text += tuneStatus;
    }
    const auto scriptStatus = scriptMusic->status();
    if (scriptMusicStream >= 0 && !scriptStatus.empty()) {
        if (!text.empty()) text += " | ";
        text += scriptStatus;
    }
    for (const auto& stream : missionStreams) if (stream->playing()) {
        if (!text.empty()) text += " | ";
        text += stream->status();
    }
    if (!missionDiagnostic.empty()) { if (!text.empty()) text += " | "; text += missionDiagnostic; }
    return text;
}

void CLinuxAudio::stop() { stopPlayback(false); }

void CLinuxAudio::releaseOutput() {
    stop();
    output->close();
}

void CLinuxAudio::stopPlayback(bool keepFrontend) {
    stopGeneratedVoice();
    stopContinuousSounds();
    stopWaterCannonSounds();
    stopAmbience();
    ambiencePaths={};
    stopPoliceHeliSounds();
    stopCharacterSpeech();
    stopWeaponLoops();
    voice->stop();
    radio->stop();
    news->stop();
    newsStream = -1;
    scriptMusic->stop();
    scriptMusicStream = -1;
    stopMissionTune();
    missionTuneSerial = UINT32_MAX;
    for (auto& stream : missionStreams) stream->stop();
    for (auto& voice : vehicleVoices) voice->stop();
    for (auto& stream : effectStreams) stream->stop();
    if(!keepFrontend)frontendVoice->stop();
    vehicleHornHeld = false;
    missionSerials.fill(UINT64_MAX);
    catalog->clear();
    catalogRoot.clear();
    missionDiagnostic.clear();
    silentSampleRemainder = 0;
    currentPath.clear();
    loadSeen = startSeen = clearSeen = radioClearSeen = radioStartSeen = UINT32_MAX;
    radioChannel = -1;
    radioVehicle = -1;
    radioScripted = false;
    stationHeldForNews = false;
    radioBroadcast = {};
    radioRoot.clear();
    policeRadioPath.clear();
    radioStations.clear();
    sceneWasPlaying = false;
    cutsceneClock.reset();
}

void CLinuxAudio::setMode(eAudioMode value) {
    const auto profile = AudioModeFromInt(int(value));
    const uint32_t rate = outputRateForMode(profile);
    if (rate == output->outputRate) {
        output->selectedMode.store(profile,std::memory_order_relaxed);
        return;
    }
    const bool reopen = enabled && output->attempted;
    output->disconnect();
    output->selectedMode.store(profile,std::memory_order_relaxed);
    output->outputRate = rate;
    output->audioProcessor = CAudioProcessor{rate};
    output->hallReverb = CNativeHallReverb{rate};
    silentSampleRemainder = 0;
    for (auto* stream : output->streams) if (stream) stream->setOutputRate(rate);
    if (reopen) output->open();
}

eAudioMode CLinuxAudio::mode() const {
    return output->selectedMode.load(std::memory_order_relaxed);
}

bool CLinuxAudio::playGeneratedVoice(
    const std::vector<int16_t>& samples, uint32_t sampleRate, std::string& error) {
    if (!enabled) {
        error = "Audio is disabled. Enable audio before previewing a voice.";
        return false;
    }
    if (samples.empty() || sampleRate < 8000 || sampleRate > 192000 ||
        samples.size() > size_t(sampleRate) * 120) {
        error = "The generated voice recording is invalid or longer than two minutes.";
        return false;
    }
    if (!output->open()) {
        error = output->error;
        return false;
    }
    std::vector<int16_t> ownedSamples(samples);
    SDL_LockAudioDevice(output->device);
    output->generatedSamples.swap(ownedSamples);
    output->generatedRate = sampleRate;
    output->generatedPosition = 0;
    output->generatedActive.store(true, std::memory_order_release);
    SDL_UnlockAudioDevice(output->device);
    error.clear();
    return true;
}

void CLinuxAudio::stopGeneratedVoice() {
    if (!output) return;
    if (output->device) SDL_LockAudioDevice(output->device);
    output->generatedActive.store(false, std::memory_order_release);
    output->generatedSamples.clear();
    output->generatedPosition = 0;
    output->generatedRate = 0;
    if (output->device) SDL_UnlockAudioDevice(output->device);
}

bool CLinuxAudio::generatedVoicePlaying() const {
    return output && output->generatedActive.load(std::memory_order_acquire);
}

void CLinuxAudio::setEnabled(bool value) {
    if (enabled == value) return;
    enabled = value;
    if (!enabled) {
        stopGeneratedVoice();
        frontendVoice->stop();
    }
    // # Gameplay cues retain their queues while muted; a transient menu click is discarded so it cannot resume unexpectedly when audio is enabled.
    if (output->device) SDL_PauseAudioDevice(output->device, enabled ? 0 : 1);
}

std::filesystem::path CLinuxAudio::findStream(const CLinuxSession& session,
    const std::vector<std::string>& names, bool missionClip) const {
    std::vector<std::filesystem::path> roots;
    auto base = session.gameRoot();
    for (unsigned level = 0; level < 3 && !base.empty(); ++level) {
        for (const auto* directory : {"AUDIO", "audio", "Audio", "MUSIC", "music"}) {
            std::error_code error;
            const auto candidate = base / directory;
            if (std::filesystem::is_directory(candidate, error)) roots.push_back(candidate);
        }
        const auto parent = base.parent_path();
        if (parent == base) break;
        base = parent;
    }
    roots.push_back(session.gameRoot());
    for (size_t key = 0; key < names.size(); ++key) {
        if (names[key].empty() || (key && names[key] == names[0])) continue;
        std::filesystem::path exactMatch;
        std::filesystem::path normalizedMatch;
        for (const auto& root : roots) {
            std::error_code error;
            for (std::filesystem::recursive_directory_iterator entry(root,
                    std::filesystem::directory_options::skip_permission_denied |
                    std::filesystem::directory_options::follow_directory_symlink, error), end;
                 entry != end; entry.increment(error)) {
                if (error) { error.clear(); continue; }
                if (entry.depth() > 5) { entry.disable_recursion_pending(); continue; }
                if (!entry->is_regular_file(error)) continue;
                const auto& path = entry->path();
                const auto extension = audioName(path.extension().string());
                const bool compressed = extension == ".at3" || extension == ".aa3" || extension == ".oma" ||
                    extension == ".mp3" || extension == ".ogg" || extension == ".flac";
#ifndef REVCS_HAS_COMPRESSED_AUDIO
                if (!CompressedStreamAvailable(path, false)) continue;
#endif
                if (extension != ".vb" && !compressed &&
                    (!missionClip || (extension != ".vag" && extension != ".wav"))) continue;
                const auto stem = audioName(path.stem().string());
                if (stem == names[key]) {
                    if (RadioSourcePriority(path, session.archive.isPsp()) == 3)
                        return path;
                    if (PreferRadioSource(path, exactMatch, session.archive.isPsp()))
                        exactMatch = path;
                    continue;
                }
                if (audioStreamKey(stem) == audioStreamKey(names[key]) &&
                    PreferRadioSource(path, normalizedMatch, session.archive.isPsp()))
                    normalizedMatch = path;
            }
        }
        if(!exactMatch.empty())return exactMatch;
        if (!normalizedMatch.empty()) return normalizedMatch;
    }
    return {};
}

std::filesystem::path CLinuxAudio::findVoice(const CLinuxSession& session) const {
    return findStream(session, {audioName(session.environment.cutscene.name),
        audioName(session.cutscene.scene().audioStreamName())});
}

void CLinuxAudio::loadCatalog(const CLinuxSession& session) {
    if (catalogRoot == session.gameRoot()) return;
    stopContinuousSounds();
    stopWaterCannonSounds();
    stopAmbience();
    stopPoliceHeliSounds();
    stopCharacterSpeech();
    stopWeaponLoops();
    catalog = std::make_shared<CNativeAudioCatalog>();
    catalogRoot = session.gameRoot();
    std::set<std::filesystem::path> banks;
    std::vector<std::filesystem::path> roots;
    auto base = session.gameRoot();
    for (unsigned level = 0; level < 3 && !base.empty(); ++level) {
        for (const auto* directory : {"AUDIO", "Audio", "audio"}) {
            std::error_code error;
            const auto path = base / directory;
            if (std::filesystem::is_directory(path, error)) roots.push_back(path);
        }
        const auto parent = base.parent_path();
        if (parent == base) break;
        base = parent;
    }
    if (roots.empty()) roots.push_back(session.gameRoot());
    for (const auto& root : roots) {
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator entry(root,
                std::filesystem::directory_options::skip_permission_denied |
                std::filesystem::directory_options::follow_directory_symlink, error), end;
             entry != end; entry.increment(error)) {
            if (error) { error.clear(); continue; }
            if (entry.depth() > 5) { entry.disable_recursion_pending(); continue; }
            if (!entry->is_regular_file(error)) continue;
            const auto& path = entry->path();
            const auto extension = audioName(path.extension().string());
            if (extension != ".sdt" && extension != ".raw") continue;
            const auto canonical = std::filesystem::weakly_canonical(path, error);
            if (error || !banks.insert(canonical).second) { error.clear(); continue; }
            if (extension == ".raw") {
                std::string diagnostic;
                catalog->addPspBank(path.wstring(), diagnostic, session.vcs());
                if (!diagnostic.empty()) missionDiagnostic = diagnostic;
                continue;
            }
            auto raw = path;
            raw.replace_extension(".RAW");
            if (!std::filesystem::is_regular_file(raw, error)) raw.replace_extension(".raw");
            const auto rawSize = std::filesystem::file_size(raw, error);
            if (error) { error.clear(); continue; }
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto length = input ? input.tellg() : std::streampos(-1);
            if (length <= 0 || uint64_t(length) > 2u * 1024u * 1024u) continue;
            std::vector<uint8_t> bytes(static_cast<size_t>(length));
            input.seekg(0);
            if (!input.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) continue;
            CSdtIndex index;
            std::string diagnostic;
            if (DecodeSdtIndex(bytes, rawSize, index, diagnostic))
                catalog->addBank(path.wstring(), index, session.vcs());
        }
    }
}

void CLinuxAudio::stopAmbience() {
    for(auto& voice:ambienceVoices) {
        if(!voice)continue;
        voice->stream.stop();
        output->detachContinuous(voice->outputSlot);
        voice.reset();
    }
    if(rainAmbienceVoice) {
        rainAmbienceVoice->stream.stop();
        output->detachContinuous(rainAmbienceVoice->outputSlot);
        rainAmbienceVoice.reset();
    }
    ambienceGains={};
    exteriorAmbience={};
    ambienceLastTime=-1.0f;
    ambienceNextProbe=0.0f;
}

void CLinuxAudio::synchronizeAmbience(CLinuxSession& session) {
    const bool outside=session.runtime.visibleArea==0;
    const float now=session.runtime.elapsed;
    if(ambienceLastTime<0.0f) {
        if(!outside)return;
        ambiencePaths={findStream(session,{"city"},true),findStream(session,{"water"},true)};
        ambienceLastTime=now;
    }
    const float elapsed=std::clamp(now-ambienceLastTime,0.0f,0.5f);
    ambienceLastTime=now;
    if(!outside)ambienceNextProbe=0.0f;
    else if(now<ambienceNextProbe-0.5f||now>=ambienceNextProbe) {
        exteriorAmbience=ProbeExteriorAmbience(session.archive.nativeWorld(),session.playerPosition);
        ambienceNextProbe=now+0.5f;
    }
    const bool paused=session.paused||session.runtime.paused||session.runtime.pauseMenu;
    const bool audible=enabled&&session.runtime.sounds&&!session.environment.cutscene.playing&&
        outside&&!session.environment.vcsAudioServiceSuppressed;
    const auto gains=ExteriorAmbienceGains(exteriorAmbience,audible,
        session.runtime.occupiedVehicle>=0);
    for(size_t index=0;index<ambienceVoices.size();++index) {
        ambienceGains[index]+=(gains[index]-ambienceGains[index])*std::clamp(elapsed*2.0f,0.0f,1.0f);
        auto& voice=ambienceVoices[index];
        if(!voice&&audible&&!ambiencePaths[index].empty()) {
            voice=std::make_unique<ContinuousVoice>();
            voice->outputSlot=output->attachContinuous(voice->stream);
            if(voice->outputSlot>=output->streams.size()) {voice.reset();continue;}
            voice->bankPath=ambiencePaths[index].wstring();
            voice->stream.start(ambiencePaths[index],0,true);
        }
        if(!voice)continue;
        voice->stream.controls(audible,paused,ambienceGains[index]);
        if(voice->stream.failed)missionDiagnostic="Ambience: "+voice->stream.status();
    }
    const float rainGain=VcsRainAmbienceGain(session.environment.weatherState.rain,
        audible,exteriorAmbience.exterior<0.5f);
    const auto* rainSample=rainGain>0?catalog->vcsSharedSample(0,239,session.archive.isPsp()):nullptr;
    if(rainSample&&!rainAmbienceVoice) {
        rainAmbienceVoice=std::make_unique<ContinuousVoice>();
        auto& voice=*rainAmbienceVoice;
        voice.outputSlot=output->attachContinuous(voice.stream);
        if(voice.outputSlot>=output->streams.size())rainAmbienceVoice.reset();
        else {
            voice.bankPath=rainSample->bankPath;
            voice.sampleSlot=rainSample->slot;
            voice.stream.start(rainSample->bankPath,0,true,rainSample->slot);
        }
    }
    if(rainAmbienceVoice)rainAmbienceVoice->stream.controls(rainSample!=nullptr,paused,rainGain);
}

void CLinuxAudio::synchronizeMission(CLinuxSession& session) {
    auto& slots = session.environment.audioSlots;
    for (size_t index = 0; index < slots.size(); ++index) {
        auto& slot = slots[index];
        auto& stream = *missionStreams[index];
        if (session.environment.audioSubsystemEnabled && !slot.name.empty() &&
            !VcsMissionAudioOwnerAlive(session.environment, slot, session.runtime.health > 0)) {
            stream.stop();
            slot.finished = true;
            session.environment.finishVcsMissionAudioRelease(index);
            missionSerials[index] = slot.serial;
            continue;
        }
        if (missionSerials[index] != slot.serial) {
            stream.stop();
            missionSerials[index] = slot.serial;
            if (!slot.name.empty()) {
                loadCatalog(session);
                const auto* sample = catalog->missionSample(slot.name,
                    PreferPspMissionAudio(mode(), session.archive.isPsp()));
                if (sample) stream.start(sample->bankPath, 0, false, sample->slot);
                else {
                    const auto path = findStream(session, {audioName(slot.name)}, true);
                    if (!path.empty()) stream.start(path);
                    else {
                        stream.loaded = false;
                        stream.finished = false;
                        stream.started = false;
                        stream.durationMilliseconds = 0;
                        stream.failed = true;
                        stream.status("Mission audio file not found: " + slot.name);
                    }
                }
            }
        }
        if (slot.name.empty()) {
            slot.vcsBackendLoading=false;
            if(slot.vcsReleasePending) {
                session.environment.finishVcsMissionAudioRelease(index);
                missionSerials[index]=slot.serial;
            }
            continue;
        }
        const bool failed = stream.failed;
        const bool loaded = stream.loaded;
        UpdateMissionAudioSlot(slot, loaded, failed, stream.finished,
            stream.started, !loaded && !failed, stream.durationMilliseconds);
        if(slot.vcsReleasePending&&!slot.vcsBackendLoading) {
            stream.stop();
            session.environment.finishVcsMissionAudioRelease(index);
            missionSerials[index]=slot.serial;
            continue;
        }
        if(slot.vcsReleasePending) {
            stream.controls(false,session.paused||session.runtime.paused||session.runtime.pauseMenu,0);
            continue;
        }
        if(slot.finished&&slot.playbackStarted&&session.environment.vcsMissionAudioAutoRelease(index)) {
            stream.stop();
            session.environment.finishVcsMissionAudioRelease(index);
            missionSerials[index]=slot.serial;
            continue;
        }
        const float distanceGain = slot.positioned ? std::clamp(1.0f -
            audioDistance(session,{slot.x,slot.y,slot.z}) / 100.0f, 0.0f, 1.0f) : 1.0f;
        stream.stereoBalance = slot.positioned ? audioBalance(session, {slot.x, slot.y, slot.z}) : 0.0f;
        stream.controls(slot.play, session.paused || session.runtime.paused || session.runtime.pauseMenu,
            session.runtime.sounds ? distanceGain : 0.0f);
        if (stream.failed && missionDiagnostic.empty())
            missionDiagnostic = "Mission audio '" + slot.name + "': " + stream.status();
    }
}

bool CLinuxAudio::playFrontendSound(const CLinuxSession& session,uint16_t event) {
    if(!enabled||!session.loaded()||!session.runtime.sounds||
        (session.active()&&(!session.environment.audioSubsystemEnabled||
            !session.environment.frontendAudioEnabled)))return false;
    loadCatalog(session);
    const auto definition=MissionEventSound(session.vcs(),event,true);
    if(definition.nativeSilent)return false;
    const CNativeSoundSample* sample=nullptr;
    if(!sample&&definition.sampleName)sample=catalog->namedVehicleSample(definition.sampleName);
    if(!sample&&definition.sample>=0) {
        sample=catalog->vcsSharedSample(definition.bank,size_t(definition.sample),session.archive.isPsp());
    }
    if(!sample||!output->open())return false;
    frontendVoice->start(sample->bankPath,0,false,sample->slot,eFrontendAmbience::Menu);
    if(definition.frequency>0&&sample->frequency>0)
        frontendVoice->pitch=definition.frequency/float(sample->frequency);
    frontendVoice->controls(true,false,definition.volume);
    return true;
}

bool CLinuxAudio::playMissionTune(const CLinuxSession& session, int32_t stream,
    bool looping, std::string& error) {
    const char* stem = VcsMusicStreamStem(stream, session.archive.isPsp());
    if (!stem) {
        error = "The mission-complete music track number is invalid.";
        return false;
    }
    const auto path = findStream(session, {stem});
    if (path.empty()) {
        error = "Mission-complete music file not found: " + std::string(stem);
        return false;
    }
    missionTune->start(path,0,looping,0,std::string(stem)=="miscom2"?
        eFrontendAmbience::MissionPassed:eFrontendAmbience::None);
    missionTuneStream = stream;
    error.clear();
    return true;
}

void CLinuxAudio::stopMissionTune() {
    missionTune->stop();
    missionTuneStream = -1;
}

void CLinuxAudio::synchronizeMissionTune(CLinuxSession& session) {
    auto& world = session.environment;
    if (world.missionPassedTune < 0) {
        if (missionTuneStream >= 0) stopMissionTune();
        missionTuneSerial = world.missionPassedTuneSerial;
        return;
    }
    if (missionTuneStream < 0 && missionTuneSerial == world.missionPassedTuneSerial) return;
    if (missionTuneStream != world.missionPassedTune ||
        missionTuneSerial != world.missionPassedTuneSerial) {
        // # Restore the music when loading a save.
        if (missionTuneStream != world.missionPassedTune) {
            std::string error;
            if (!playMissionTune(session, world.missionPassedTune, world.missionTuneLoop, error)) {
                missionTune->status(error);
                missionTuneSerial = world.missionPassedTuneSerial;
                return;
            }
        }
        missionTuneSerial = world.missionPassedTuneSerial;
    }
    const bool interrupted = session.paused || session.runtime.paused || session.runtime.pauseMenu;
    const float fade = world.musicDoesFade ? 1.0f - std::clamp(world.fadeAlpha, 0.0f, 1.0f) : 1.0f;
    missionTune->controls(true, interrupted, session.runtime.sounds ? fade : 0.0f);
    if (missionTune->finished) {
        stopMissionTune();
        world.missionPassedTune = -1;
        world.missionTuneLoop = false;
    }
}

void CLinuxAudio::synchronizeScriptMusic(CLinuxSession& session) {
    const auto& world = session.environment;
    const auto selection =
        SelectScriptMusic(world.musicEmitters,
            {session.playerPosition.x, session.playerPosition.y, session.playerPosition.z});
    if (selection.stream != scriptMusicStream) {
        scriptMusic->stop();
        scriptMusic->status({});
        scriptMusicStream = selection.stream;
        if (const char* stem = VcsMusicStreamStem(selection.stream, session.archive.isPsp())) {
            const auto path = findStream(session, {stem});
            if (path.empty()) scriptMusic->status("Mission music file not found: " + std::string(stem));
            else {
                const int32_t position=selection.stream>=0&&
                    size_t(selection.stream)<world.scriptMusicStartPositions.size()?
                    world.scriptMusicStartPositions[size_t(selection.stream)]:0;
                scriptMusic->start(path,RadioScriptPositionSeconds(position,session.vcs(),
                    session.archive.isPsp()),true);
            }
        }
    }
    const bool interrupted = session.paused || session.runtime.paused || session.runtime.pauseMenu;
    const float fade = world.musicDoesFade ? 1.0f - std::clamp(world.fadeAlpha, 0.0f, 1.0f) : 1.0f;
    const bool audible = session.runtime.sounds && !world.cutscene.playing && missionTuneStream < 0;
    scriptMusic->controls(selection.stream >= 0, interrupted, audible ? selection.gain * fade : 0.0f);
}

void CLinuxAudio::synchronizeVehicles(CLinuxSession& session) {
    auto& runtime = session.runtime;
    if (!enabled || !runtime.sounds) {
        for (auto& voice : vehicleVoices) if (voice->vehicle >= 0) voice->stop();
        return;
    }
    loadCatalog(session);
    std::vector<std::pair<float, int>> candidates;
    const size_t count = std::min(session.vehicles.size(), runtime.vehicles.size());
    const int remoteVehicle=VcsRemoteVehicleSlot(runtime);
    for (size_t index = 0; index < count; ++index) {
        const auto& vehicle = runtime.vehicles[index];
        const bool flatTyre=VehicleHasRollingFlatTyre(vehicle)&&std::fabs(vehicle.speed)>.001f;
        if (vehicle.model >= runtime.modelDefinitions.size() ||
            runtime.modelDefinitions[vehicle.model].bicycle() ||
            (!flatTyre&&(vehicle.health <= 0 || (!vehicle.engineOn && !vehicle.siren)))) continue;
        const bool occupied = int(index) == runtime.occupiedVehicle;
        const bool remote=int(index)==remoteVehicle;
        if (!flatTyre&&!vehicle.hasDriver && !vehicle.missionDriver && !vehicle.siren && !occupied &&
            !remote && vehicle.autoPilotMission != 14) continue;
        const auto& point = session.vehicles[index].position;
        const float distance = audioDistance(session,point);
        const bool retained = std::any_of(vehicleVoices.begin(), vehicleVoices.end(),
            [&](const auto& voice) { return voice->vehicle == int(index) && voice->model == vehicle.model; });
        const float range = vehicle.siren ? 75.0f :
            std::max({60.0f,RetailSkidRange,RetailEngineRange});
        if (occupied || distance < range + (retained ? 5.0f : 0.0f))
            candidates.emplace_back(occupied ? -1000.0f : distance - (retained ? 8.0f : 0.0f), int(index));
    }
    std::sort(candidates.begin(), candidates.end());
    if (candidates.size() > vehicleVoices.size()) candidates.resize(vehicleVoices.size());
    for (auto& voice : vehicleVoices) {
        const bool keep = std::any_of(candidates.begin(), candidates.end(),
            [&](const auto& candidate) { return candidate.second == voice->vehicle; });
        if (!keep && voice->vehicle >= 0) voice->stop();
    }
    const bool paused = session.paused || runtime.paused || runtime.pauseMenu;
    for (const auto& candidate : candidates) {
        auto entry = std::find_if(vehicleVoices.begin(), vehicleVoices.end(),
            [&](const auto& voice) { return voice->vehicle == candidate.second; });
        if (entry == vehicleVoices.end())
            entry = std::find_if(vehicleVoices.begin(), vehicleVoices.end(),
                [](const auto& voice) { return voice->vehicle < 0; });
        if (entry == vehicleVoices.end()) continue;
        auto& voice = **entry;
        const auto& vehicle = runtime.vehicles[size_t(candidate.second)];
        const auto& actor = session.vehicles[size_t(candidate.second)];
        const auto& definition = runtime.modelDefinitions[vehicle.model];
        const bool engineAudible=vehicle.engineOn&&vehicle.health>0;
        const bool occupied = candidate.second == runtime.occupiedVehicle;
        if (voice.vehicle >= 0 && (voice.model != vehicle.model || voice.playerVehicle != occupied ||
            voice.scriptHandle != vehicle.scriptHandle)) voice.stop();
        if (voice.vehicle < 0) {
            voice.vehicle = candidate.second;
            voice.scriptHandle = vehicle.scriptHandle;
            voice.model = vehicle.model;
            voice.playerVehicle = occupied;
            voice.retryAt = 0;
        }
        const auto startLayer = [&](size_t layer, const CNativeSoundSample* sample, bool loop) {
            if (!sample) return;
            auto& stream = *voice.layers[layer];
            stream.start(sample->bankPath, 0, loop, sample->slot);
        };
        const bool bobo=definition.vcsModelLayout&&definition.hasNativeAudio&&definition.modelId==208&&!occupied;
        if (engineAudible&&!bobo&&runtime.elapsed >= voice.retryAt &&
            (voice.layers[0]->finished || voice.layers[0]->failed || !voice.layers[0]->worker.joinable() ||
             voice.layers[1]->finished || voice.layers[1]->failed || !voice.layers[1]->worker.joinable())) {
            voice.retryAt = runtime.elapsed + 1.0f;
            const auto pair = catalog->enginePair(definition,actor.water,occupied,session.archive.isPsp());
            for (size_t layer = 0; layer < 2; ++layer) {
                auto& stream = *voice.layers[layer];
                if (pair[layer] && (!stream.worker.joinable() || stream.finished || stream.failed))
                    startLayer(layer, pair[layer], true);
            }
        }
        const float rev = vehicle.nativeHandling ? std::clamp(vehicle.transmission.rpm +
            std::fabs(vehicle.throttle) * .12f, 0.0f, 1.0f) : std::clamp(
            std::fabs(vehicle.speed) / std::max(1.0f, vehicle.handlingTopSpeed) +
            std::fabs(vehicle.throttle) * .35f, 0.0f, 1.0f);
        const float distance = occupied ? 0.0f : audioDistance(session,actor.position);
        const float gain = engineAudible?
            .32f * RetailSoundVolume(127, RetailEngineRange, distance) / 127.0f:0;
        const float effectGain = .32f * std::clamp(1 - distance / 75.0f, 0.0f, 1.0f);
        const bool idleAvailable = voice.layers[0]->worker.joinable() && !voice.layers[0]->failed;
        const bool revAvailable = voice.layers[1]->worker.joinable() && !voice.layers[1]->failed;
        if(bobo) {
            if(voice.layers[0]->worker.joinable())voice.layers[0]->stop();
            const bool wheelsOnGround=vehicle.contactsValid?
                std::any_of(vehicle.wheelContacts.begin(),vehicle.wheelContacts.end(),[](bool value){return value;}):
                vehicle.grounded;
            auto state=voice.bobo;
            const auto sound=VcsBoboMotorSound(state,vehicle.speed/50.0f,
                definition.maximumTransmissionVelocity,vehicle.throttle,wheelsOnGround,
                uint32_t(candidate.second),distance);
            if(!paused)voice.bobo=state;
            auto& motor=*voice.layers[1];
            if(!sound.volume) {
                if(motor.worker.joinable())motor.stop();
            } else {
                const auto* sample=catalog->vcsSharedSample(0,74,session.archive.isPsp());
                if(sample&&(!motor.worker.joinable()||motor.finished||motor.failed))startLayer(1,sample,true);
                if(sample&&sample->frequency)motor.pitch=float(sound.frequency)/float(sample->frequency);
                motor.controls(true,paused,float(sound.volume)/127.0f);
            }
        } else {
            voice.layers[0]->controls(idleAvailable, paused, gain * (revAvailable ? std::sqrt(1 - rev) : 1));
            voice.layers[0]->pitch = .9f + rev * .3f;
            voice.layers[1]->controls(revAvailable, paused, gain * (idleAvailable ? std::sqrt(rev) : 1));
            voice.layers[1]->pitch = .75f + rev * .8f;
        }
        const bool vcsAudio = definition.vcsModelLayout && definition.hasNativeAudio;
        const auto flat=VehicleFlatTyreLoop(*catalog,vehicle,session.archive.isPsp());
        const bool flatAdmitted=session.environment.audioSubsystemEnabled&&
            !session.environment.vcsAudioServiceSuppressed;
        const float flatGain=flatAdmitted?VehicleTyreSoundGain(flat,distance):0;
        auto& flatStream=*voice.layers[6];
        if(!flat.sample||flatGain<=0) {
            if(flatStream.worker.joinable())flatStream.stop();
        } else {
            if(!flatStream.worker.joinable()||flatStream.finished||flatStream.failed)
                startLayer(6,flat.sample,true);
            flatStream.pitch=flat.pitch;flatStream.controls(true,paused,flatGain);
        }
        const float slip = actor.water || !vehicle.skidRoadContact ? 0.0f : vehicle.tyreSlip;
        auto& skid = *voice.layers[2];
        const auto skidVolume = RetailSkidVolume(slip, distance);
        if (!skidVolume) { if (skid.worker.joinable()) skid.stop(); }
        else {
            const auto* sample = vcsAudio ? catalog->vcsSharedSample(0,260,session.archive.isPsp()) : catalog->vehicleNoise(false,int(session.archive.isPsp()));
            if (sample && (!skid.worker.joinable() || skid.finished || skid.failed))
                startLayer(2, sample, true);
            if (sample && sample->frequency) skid.pitch = RetailSkidFrequency(slip) / sample->frequency;
            skid.controls(true, paused, skidVolume / 127.0f);
        }
        auto& siren = *voice.layers[3];
        if (!vehicle.siren) { if (siren.worker.joinable()) siren.stop(); }
        else {
            const auto* sample = catalog->vehicleSirenSample(definition, session.archive.isPsp());
            if (sample && (!siren.worker.joinable() || siren.finished || siren.failed)) {
                startLayer(3, sample, true);
                const auto frequency=definition.sirenFrequency;
                if (sample->frequency&&frequency) siren.pitch = float(frequency) / float(sample->frequency);
            }
            const float sirenGain=vcsAudio?std::min(1.0f,effectGain*2):
                RetailSoundVolume(80,110.0f,distance)/127.0f;
            siren.controls(true, paused, sirenGain);
        }
        auto& acceleration = *voice.layers[4];
        const bool accelerating = vcsAudio && occupied && definition.audioBank >= 4 && definition.audioBank <= 27 &&
            !actor.water && vehicle.throttle > .15f && vehicle.speed > .4f && !vehicle.handbrake && vehicle.grounded;
        if (!accelerating) {
            if (acceleration.worker.joinable()) acceleration.stop();
            voice.accelerationGear = UINT32_MAX;
        } else if (voice.accelerationGear != vehicle.transmission.gear) {
            if (acceleration.worker.joinable()) acceleration.stop();
            voice.accelerationGear = vehicle.transmission.gear;
            startLayer(4, catalog->vcsSample(definition.audioBank,0,session.archive.isPsp()), false);
        }
        acceleration.controls(accelerating, paused, gain);
        acceleration.pitch = .9f + rev * .3f;
        if (accelerating && acceleration.started && !acceleration.finished && !acceleration.failed)
            voice.layers[1]->gain = 0;
        auto& horn = *voice.layers[5];
        const bool hornActive = occupied && runtime.playerControl && vehicleHornHeld;
        if (!hornActive) {
            if (horn.worker.joinable()) horn.stop();
        } else {
            const auto* sample = vcsAudio ? catalog->vcsVehicleSample(definition.hornSample, session.archive.isPsp()) :
                catalog->vehicleNoise(true, int(session.archive.isPsp()));
            if (sample && (!horn.worker.joinable() || horn.finished || horn.failed)) {
                startLayer(5, sample, true);
                if (sample->frequency) {
                    if (vcsAudio) horn.pitch = float(definition.hornFrequency) / float(sample->frequency);
                }
            }
            horn.controls(true, paused, std::min(1.0f, effectGain * 2));
        }
    }
}

void CLinuxAudio::stopContinuousSounds() {
    output->resprayMotors.stop();
    for (const auto& voice : continuousVoices)
        output->detachContinuous(voice.second->outputSlot);
    continuousVoices.clear();
}

void CLinuxAudio::synchronizeContinuousSounds(CLinuxSession& session) {
    CResprayMotors::Sounds frame;
    const auto& sounds = output->resprayMotors.mix(session.environment, frame);
    for (auto voice = continuousVoices.begin(); voice != continuousVoices.end();) {
        const auto sound = sounds.find(voice->first);
        if (sound == sounds.end() || sound->second.id != voice->second->id) {
            output->detachContinuous(voice->second->outputSlot);
            voice = continuousVoices.erase(voice);
        } else {
            ++voice;
        }
    }
    const bool paused = session.paused || session.runtime.paused || session.runtime.pauseMenu;
    for (const auto& entry : sounds) {
        const auto& sound = entry.second;
        const auto definition = entry.first < 0 ? ResprayMotorSound(session.vcs()) :
            VcsContinuousSound(sound.id);
        if(definition.nativeSilent)continue;
        const auto* sample = definition.sampleName ? catalog->namedVehicleSample(definition.sampleName) :
            definition.sample < 0 ? nullptr : catalog->vcsSharedSample(definition.bank,
            size_t(definition.sample), session.archive.isPsp());
        if (!sample) {
            missionDiagnostic = "Missing sound " +
                std::to_string(sound.id);
            continue;
        }
        auto voice = continuousVoices.find(entry.first);
        if (voice == continuousVoices.end()) {
            auto created = std::make_unique<ContinuousVoice>();
            created->id = sound.id;
            created->outputSlot = output->attachContinuous(created->stream);
            if (created->outputSlot >= output->streams.size()) {
                missionDiagnostic = "Too many repeating sounds are already playing.";
                continue;
            }
            created->stream.start(sample->bankPath, 0, true, sample->slot);
            if (definition.frequency > 0 && sample->frequency > 0)
                created->stream.pitch = definition.frequency / float(sample->frequency);
            voice = continuousVoices.emplace(entry.first, std::move(created)).first;
        }
        const float distance = audioDistance(session,{sound.position[0],sound.position[1],sound.position[2]});
        auto& stream = voice->second->stream;
        stream.controls(true, paused, session.runtime.sounds ? ScriptSoundGain(definition, distance) : 0);
        if (stream.failed)
            missionDiagnostic = "Repeating sound " + std::to_string(sound.id) + ": " + stream.status();
    }
}

void CLinuxAudio::stopWaterCannonSounds() {
    for(auto& voice:waterCannonVoices) {
        if(!voice)continue;
        voice->stream.stop();
        output->detachContinuous(voice->outputSlot);
        voice.reset();
    }
}

void CLinuxAudio::synchronizeWaterCannonSounds(CLinuxSession& session) {
    const auto* sample=VcsWaterCannonSample(*catalog,session.archive.isPsp());
    const bool paused=session.paused||session.runtime.paused||session.runtime.pauseMenu;
    for(size_t index=0;index<waterCannonVoices.size();++index) {
        const auto& cannon=session.runtime.waterCannons[index];
        const auto& position=cannon.samples[cannon.current].position;
        const float gain=cannon.ownerSlot<0||!sample||!sample->frequency||!session.runtime.sounds?0.0f:
            VcsWaterCannonGain(audioDistance(session,{position[0],position[1],position[2]}));
        auto& voice=waterCannonVoices[index];
        if(voice&&sample&&(voice->bankPath!=sample->bankPath||voice->sampleSlot!=sample->slot)) {
            voice->stream.stop();output->detachContinuous(voice->outputSlot);voice.reset();
        }
        if(gain<=0) {
            if(voice) {voice->stream.stop();output->detachContinuous(voice->outputSlot);voice.reset();}
            continue;
        }
        if(!voice) {
            voice=std::make_unique<ContinuousVoice>();
            voice->outputSlot=output->attachContinuous(voice->stream);
            if(voice->outputSlot>=output->streams.size()) {voice.reset();continue;}
            voice->bankPath=sample->bankPath;voice->sampleSlot=sample->slot;
            voice->stream.start(sample->bankPath,0,true,sample->slot);
            voice->stream.pitch=VcsWaterCannonPitch(sample->frequency);
        }
        voice->stream.controls(true,paused,gain);
    }
}

void CLinuxAudio::stopPoliceHeliSounds() {
    for(auto& entry:policeHeliVoices) {
        entry.second->stream.stop();
        output->detachContinuous(entry.second->outputSlot);
    }
    policeHeliVoices.clear();
}

void CLinuxAudio::synchronizePoliceHeliSounds(CLinuxSession& session) {
    const auto* sample=VcsPoliceHeliDistantSample(*catalog,session.archive.isPsp());
    const bool paused=session.paused||session.runtime.paused||session.runtime.pauseMenu;
    std::set<int32_t> live;
    for(size_t slot=0;slot<session.vehicles.size()&&slot<session.runtime.vehicles.size();++slot) {
        const auto& vehicle=session.runtime.vehicles[slot];
        if(!sample||!sample->frequency||!session.runtime.sounds||!vehicle.nativeDefinition.vcsModelLayout||
            vehicle.nativeDefinition.modelId!=261||vehicle.nativeDefinition.nativeType!=4)continue;
        const float gain=VcsPoliceHeliDistantGain(vehicle.rotorSpeed,
            audioDistance(session,session.vehicles[slot].position));
        if(gain<=0)continue;
        const int32_t key=int32_t(slot);
        auto found=policeHeliVoices.find(key);
        if(found!=policeHeliVoices.end()&&(found->second->vehicleHandle!=vehicle.scriptHandle||
            found->second->bankPath!=sample->bankPath||found->second->sampleSlot!=sample->slot)) {
            found->second->stream.stop();output->detachContinuous(found->second->outputSlot);
            policeHeliVoices.erase(found);found=policeHeliVoices.end();
        }
        if(found==policeHeliVoices.end()) {
            auto voice=std::make_unique<ContinuousVoice>();
            voice->vehicleHandle=vehicle.scriptHandle;voice->bankPath=sample->bankPath;voice->sampleSlot=sample->slot;
            voice->outputSlot=output->attachContinuous(voice->stream);
            if(voice->outputSlot>=output->streams.size())continue;
            voice->stream.start(sample->bankPath,0,true,sample->slot);
            found=policeHeliVoices.emplace(key,std::move(voice)).first;
        }
        found->second->stream.controls(true,paused,gain);
        live.insert(key);
    }
    for(auto it=policeHeliVoices.begin();it!=policeHeliVoices.end();) {
        if(live.count(it->first)) {++it;continue;}
        it->second->stream.stop();output->detachContinuous(it->second->outputSlot);
        it=policeHeliVoices.erase(it);
    }
}

void CLinuxAudio::stopCharacterSpeech() {
    for(const auto& entry:characterVoices)output->detachContinuous(entry.second->outputSlot);
    characterVoices.clear();characterSpeechGlobal={};characterSpeechCamera={};
    for(const auto& entry:severedVoices)output->detachContinuous(entry.second->outputSlot);
    severedVoices.clear();
}

bool CLinuxAudio::queueCharacterSpeech(CLinuxSession& session,int speaker,uint16_t event) {
    if (event < 0x66 || event > 0x9F ||
        session.paused||session.runtime.paused||
        session.runtime.pauseMenu||session.environment.cutscene.playing)return false;
    const auto actor=ResolveCharacterSpeechActor(session.runtime,session.environment,
        session.pedestrians,session.playerPosition,speaker);
    if (!actor.valid) return false;
    if(!CharacterVoiceAvailable(session.vcs(),actor.enabled,actor.alive,event))return false;
    if(CarjackSpeechEvent(session.vcs(),event)&&(!actor.alive||
        !session.environment.audioSubsystemEnabled||
        (session.environment.vcsAudioServiceSuppressed)))return false;
    auto found=characterVoices.find(actor.key);
    const bool newActor=found==characterVoices.end();
    if(newActor) {
        auto created=std::make_unique<CharacterVoice>();created->speaker=speaker;
        found=characterVoices.emplace(actor.key,std::move(created)).first;
    }
    const auto camera=session.camera.initialized?session.camera.eye:audioListener(session);
    auto& state=found->second->state;
    const auto random=[&]{return characterSpeechGlobal.nextRandom();};
    const bool queued = QueueVcsCharacterSpeech(state.queue, event,
        session.environment.gameMilliseconds, actor.position.z, camera.z, characterSpeechCamera.averageDisplacement, random);
    if(newActor&&!queued)characterVoices.erase(found);
    return queued;
}

void CLinuxAudio::synchronizeCharacterSpeech(CLinuxSession& session) {
    static CVcsSpeechAudio nativeSpeechAudio;
    const bool paused=session.paused||session.runtime.paused||session.runtime.pauseMenu;
    const bool cutscene=session.environment.cutscene.playing;
    const auto registerFire=[&](int speaker) {
        const auto actor=ResolveCharacterSpeechActor(session.runtime,session.environment,
            session.pedestrians,session.playerPosition,speaker);
        if(!actor.valid||characterVoices.count(actor.key)||!CharacterHasActiveFire(
            session.runtime,session.environment,session.archive.nativeWorld(),actor))return;
        auto created=std::make_unique<CharacterVoice>();created->speaker=speaker;
        characterVoices.emplace(actor.key,std::move(created));
    };
    if(!paused&&!cutscene) {
        registerFire(-1);
        for(size_t index=0;index<session.runtime.pedestrians.size();++index)registerFire(int(index));
        for(const auto& entry:session.environment.missionCharacters)
            registerFire(int(session.runtime.pedestrians.size())+entry.first);
    }
    std::vector<int64_t> serviceOrder;
    for(const auto& entry:characterVoices) {
        auto& current=*entry.second;
        if(current.stream&&(current.stream->finished||current.stream->failed||
            current.stream->cancelled||(current.stream->exhausted&&!current.stream->loaded))) {
            if(current.stream->failed) {
                current.stream->stop();
                missionDiagnostic="Character speech: "+current.stream->status();
            }
            current.releaseStream(*output);
        }
        serviceOrder.push_back(entry.first);
    }
    const auto speakerForKey=[&](int64_t key) {
        return key<0?-1:FindCharacterSpeechSpeaker(session.runtime,session.environment,uint64_t(key));
    };
    bool servicedNativeComment=false;
    std::sort(serviceOrder.begin(),serviceOrder.end(),[&](int64_t a,int64_t b){return speakerForKey(a)<speakerForKey(b);});
    for(int64_t key:serviceOrder) {
        auto entry=characterVoices.find(key);
        const int speaker=speakerForKey(key);
        if(speaker==-2) {
            output->detachContinuous(entry->second->outputSlot);characterVoices.erase(entry);continue;
        }
        const auto actor=ResolveCharacterSpeechActor(session.runtime,session.environment,
            session.pedestrians,session.playerPosition,speaker);
        if(!actor.valid||actor.key!=key) {
            output->detachContinuous(entry->second->outputSlot);characterVoices.erase(entry);continue;
        }
        auto& current=*entry->second;current.speaker=speaker;
        if(current.stream && !CharacterVoiceAvailable(session.vcs(),actor.enabled,actor.alive,current.state.pendingAudioEvent))
            current.releaseStream(*output);
        const uint16_t pendingEvent=current.state.pendingAudioSample>=0?current.state.pendingAudioEvent:
            current.state.queue.pending;
        if(!CharacterVoiceAvailable(session.vcs(),actor.enabled,actor.alive,pendingEvent)) {
            current.state.queue.pending=NoCharacterSpeech;
        }
        const float gain=actor.player?1.0f:std::clamp(1.0f-audioDistance(session,actor.position)/50.0f,0.0f,1.0f);
        if(current.stream) {
            if(!actor.player)current.stream->stereoBalance=audioBalance(session,actor.position);
            current.stream->controls(!cutscene&&current.state.pendingAudioSample<0,paused,gain);
        }
        if(cutscene) {
            current.releaseStream(*output);
            current.state.queue.pending=NoCharacterSpeech;
        } else if(!paused) {
            auto& pending=current.state;
            if(pending.pendingAudioSample>=0) {
                if(current.stream->loaded&&!current.stream->failed&&!session.environment.vcsAudioServiceSuppressed) {
                    if(servicedNativeComment)continue;
                    servicedNativeComment=true;
                    float pitch=1;
                    const bool accepted = nativeSpeechAudio.admit(pending.pendingAudioSample,
                        pending.pendingAudioEvent, pending.pendingAudioFrequency, true, false, vcsAudioRandom, pitch);
                    pending.pendingAudioSample=-1;
                    if(accepted) {
                        current.stream->pitch=pitch;
                        current.stream->controls(true,false,gain);
                        ++current.starts;
                    } else current.releaseStream(*output);
                }
                continue;
            }
            CCharacterSpeechService context;
            context.player=actor.player;context.suppressedAnimation=actor.suppressedAnimation;
            context.burning=CharacterHasActiveFire(session.runtime,session.environment,session.archive.nativeWorld(),actor);
            const int admitted =
                ServiceVcsCharacterSpeech(current.state.queue,characterSpeechGlobal,
                    session.environment.gameMilliseconds, context, [&]{return characterSpeechGlobal.nextRandom();});
            if(admitted>=0&&CharacterVoiceAvailable(session.vcs(),actor.enabled,actor.alive,uint16_t(admitted))) {
                const auto* range = CharacterSpeechRange(actor, uint16_t(admitted));
                if(range&&range->count&&(!actor.player||current.state.admitPlayerSpeech(session.vcs(),uint16_t(admitted)))) {
                    const int selected=current.state.choose(*range,characterSpeechGlobal.nextRandom());
                    const auto* sample = selected < 0 ? nullptr :
                        catalog->vcsSample(2, size_t(selected), session.archive.isPsp());
                    const bool blocked = nativeSpeechAudio.blocked(selected, uint16_t(admitted));
                    if(sample&&sample->frequency&&gain>=.02f&&!blocked&&current.acquireStream(*output)) {
                        current.stream->start(sample->bankPath,0,false,sample->slot);
                        current.stream->controls(false,false,gain);current.sample=selected;
                        current.state.pendingAudioSample=selected;
                        current.state.pendingAudioEvent=uint16_t(admitted);
                        current.state.pendingAudioFrequency=sample->frequency;
                    }
                }
            }
        }
    }
}

void CLinuxAudio::stopWeaponLoops() {
    for(auto& voice:weaponLoopVoices)if(voice) {
        voice->stream.stop();output->detachContinuous(voice->outputSlot);voice.reset();
    }
}

void CLinuxAudio::serviceWeaponLoops(CLinuxSession& session) {
    const bool allowed=enabled&&session.runtime.sounds&&
        session.environment.audioSubsystemEnabled&&!session.environment.vcsAudioServiceSuppressed&&
        !session.environment.cutscene.playing;
    const bool paused=session.paused||session.runtime.paused||session.runtime.pauseMenu;
    for(auto& voice:weaponLoopVoices)if(voice) {
        if(!allowed||!voice->state.live(session.runtime.elapsed)||voice->stream.failed) {
            voice->stream.stop();output->detachContinuous(voice->outputSlot);voice.reset();
        } else voice->stream.controls(true,paused,voice->stream.gain);
    }
}

void CLinuxAudio::synchronizeEffects(CLinuxSession& session) {
    serviceWeaponLoops(session);
    auto events = std::move(session.runtime.soundEvents);
    session.runtime.soundEvents.clear();
    auto scriptEvents=std::move(session.environment.scriptSounds);
    session.environment.scriptSounds.clear();
    if(session.environment.vcsAudioServiceSuppressed) {
        for(const auto& event:scriptEvents)if(event.vcsVehicle039a||event.vcsVehicleAudioEvent>=0||
            (event.frontend&&VcsFrontendUsesAudioRandom(event.id))||
            (!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id)))
            session.environment.scriptSounds.push_back(event);
        scriptEvents.erase(std::remove_if(scriptEvents.begin(),scriptEvents.end(),
            [](const auto& event) {return event.vcsVehicle039a||event.vcsVehicleAudioEvent>=0||
                (event.frontend&&VcsFrontendUsesAudioRandom(event.id))||
                (!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id));}),scriptEvents.end());
    }
    const bool paused = session.paused || session.runtime.paused || session.runtime.pauseMenu;
    const auto balanceAt=[&](const CVector& position) {
        return audioBalance(session,position);
    };
    for(auto it=severedVoices.begin();it!=severedVoices.end();) {
        auto& voice=*it->second;
        if(!enabled || !session.runtime.sounds || !session.environment.audioSubsystemEnabled ||
            (session.environment.vcsAudioServiceSuppressed) ||
            session.environment.cutscene.playing || voice.stream.finished || voice.stream.failed ||
            !CurrentSeveredVoice(session.runtime,session.environment,voice.stream.severedVoice,!voice.stream.started)) {
            output->detachContinuous(voice.outputSlot);
            it=severedVoices.erase(it);
        } else {
            const auto& event=voice.stream.severedVoice;
            const float distance=audioDistance(session,event.position);
            voice.stream.controls(true,paused,event.volume*DismembermentScreamGain(distance));
            voice.stream.stereoBalance=balanceAt(event.position);
            ++it;
        }
    }
    for (auto& stream : effectStreams) {
        stream->paused = paused;
        if ((!enabled || !session.runtime.sounds) && stream->worker.joinable()) stream->stop();
    }
    if(!enabled||!session.runtime.sounds){
        if(VcsAudioEventAdmitted(session.environment.audioSubsystemEnabled,
            session.environment.vcsAudioServiceSuppressed))
            for(const auto& event:events)
                if(IsPedContactSound(event))
                    ResolveVcsPedContactAudio(*catalog,event,session.runtime.groundSurface,
                        session.archive.isPsp(),vcsAudioRandom);
        if(VcsAudioEventAdmitted(session.environment.audioSubsystemEnabled,
            session.environment.vcsAudioServiceSuppressed))
            for(const auto& event:scriptEvents) {
                if(event.vcsVehicle039a)Vcs039aVehicleSound(vcsAudioRandom);
                else if(event.vcsVehicleAudioEvent>=0)
                    VcsSuspensionScriptSound(uint16_t(event.vcsVehicleAudioEvent),vcsAudioRandom);
                else if(event.frontend&&session.environment.frontendAudioEnabled&&
                    VcsFrontendUsesAudioRandom(event.id)) {
                    auto definition=VcsPrepareSharedFrontendSound(event.id,vcsAudioRandom,event.frontendParameter);
                    const auto* sample=catalog->vcsSharedSample(definition.bank,size_t(definition.sample),session.archive.isPsp());
                    VcsFinishSharedFrontendSound(definition,event.id,vcsAudioRandom,
                        sample?sample->frequency:0);
                }
                else if(!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id)) {
                    auto definition=VcsScriptSound(event.id);
                    VcsPrepareScriptAudioRandom(definition,event.id,vcsAudioRandom);
                    const auto* sample=definition.sample>=0?catalog->vcsSharedSample(definition.bank,size_t(definition.sample),session.archive.isPsp()):nullptr;
                    VcsApplyScriptAudioRandom(definition,event.id,vcsAudioRandom,sample?sample->frequency:0);
                }
            }
        stopCharacterSpeech();return;
    }
    loadCatalog(session);
    EnsureCharacterSpeechIdentities(session.runtime,session.environment);
    if(!paused&&!session.environment.cutscene.playing) {
        const auto camera=session.camera.initialized?session.camera.eye:audioListener(session);
        characterSpeechCamera.update(camera.x,camera.y,camera.z,session.environment.gameMilliseconds);
    }
    const auto stopGrappleVoice=[&](uint64_t identity) {
        auto slot=effectStreams.end();
        for(auto stream=effectStreams.begin();stream!=effectStreams.end();++stream) {
            if(!GrappleVoiceMatches(**stream,identity))continue;
            (*stream)->stop();
            slot=stream;
        }
        return slot;
    };
    const auto interruptSpeech=[&](const CSoundEvent& event) {
        if(event.speaker< -1||!event.speakerIdentity)return;
        const int64_t key=event.speaker<0?-1:int64_t(event.speakerIdentity);
        const auto voice=characterVoices.find(key);
        if(voice==characterVoices.end())return;
        output->detachContinuous(voice->second->outputSlot);
        characterVoices.erase(voice);
    };
    for (const auto& event : events) {
        if(event.type==eSound::GrappleScreamStop) {
            // # The actor can be dead or its slot reused by the impact frame.
            stopGrappleVoice(event.speakerIdentity);
            continue;
        }
        const bool dismembermentScream=event.type==eSound::DismembermentScream;
        const bool grappleScream=GrappleVoiceCue(event.type);
        const bool characterScream=dismembermentScream||grappleScream;
        if(event.severedHeadVoice && (paused || session.environment.cutscene.playing ||
            !CurrentSeveredVoice(session.runtime,session.environment,event)))continue;
        if(dismembermentScream && !event.severedHeadVoice) {
            const int speaker=event.speakerIdentity?FindCharacterSpeechSpeaker(
                session.runtime,session.environment,event.speakerIdentity):event.speaker;
        }
        const CNativeSoundSample* screamSample=nullptr;
        const CNativeSoundSample* boxSample=nullptr;
        if(characterScream) {
            if(!session.environment.audioSubsystemEnabled||
                (session.environment.vcsAudioServiceSuppressed))continue;
            if(grappleScream) {
                if(paused)continue;
                screamSample=ResolveGrappleScream(*catalog,session.runtime,session.environment,
                    session.pedestrians,event,session.archive.isPsp(),characterSpeechGlobal.nextRandom());
                if(!screamSample)continue;
            } else {
                screamSample=ResolveDismembermentScream(*catalog,event,session.vcs(),
                    session.archive.isPsp(),characterSpeechGlobal.nextRandom());
            }
            if(!screamSample && !event.severedHeadVoice) {
                missionDiagnostic="A native dismemberment voice sample is unavailable.";continue;
            }
            if(event.severedHeadVoice)
                for(auto& prior:effectStreams)
                    if(prior->reactionSpeaker==event.speakerIdentity)prior->stop();
            if(dismembermentScream)interruptSpeech(event);
            if(event.severedHeadCrack)boxSample=ResolveHeadCrack(*catalog,session.vcs(),session.archive.isPsp());
            if(!screamSample && !boxSample)continue;
        }
        const int speaker=event.speakerIdentity?FindCharacterSpeechSpeaker(
            session.runtime,session.environment,event.speakerIdentity):event.speaker;
        if (event.nativeSpeech >= 0) {
            if(speaker!=-2)queueCharacterSpeech(session,speaker,uint16_t(event.nativeSpeech));
            continue;
        }
        const bool nativePlayerDeath=IsPlayerDeathSound(event,session.vcs());
        if(event.type==eSound::Damage&&!nativePlayerDeath)continue;
        if(event.type==eSound::MeleeSwing)
            queueCharacterSpeech(session,speaker,uint16_t(eSpeechEvent::Attack));
        if(event.type==eSound::WeaponShot)
            queueCharacterSpeech(session,speaker,uint16_t(eSpeechEvent::Shoot));
        if(!nativePlayerDeath&&(event.nativeSpeech>=0||event.type==eSound::Damage)) {
            const auto& world=session.environment;
            bool speechEnabled=world.playerSpeechEnabled;
            if(event.speaker>=0) {
                speechEnabled=true;
                if(size_t(event.speaker)>=session.runtime.pedestrians.size()) {
                    const int32_t handle=event.speaker-int32_t(session.runtime.pedestrians.size());
                    const auto character=world.missionCharacters.find(handle);
                    if(character!=world.missionCharacters.end())speechEnabled=character->second.speechEnabled;
                }
            }
            if(!speechEnabled)continue;
        }
        const bool nativePedContact=IsPedContactSound(event);
        if(nativePedContact&&!VcsAudioEventAdmitted(session.environment.audioSubsystemEnabled,
            session.environment.vcsAudioServiceSuppressed))continue;
        const auto pedContact=nativePedContact?ResolveVcsPedContactAudio(*catalog,event,
            session.runtime.groundSurface,session.archive.isPsp(),vcsAudioRandom):CPedContactAudio{};
        const CNativeSoundSample* sample=screamSample?screamSample:boxSample?boxSample:pedContact.sample;
        const bool nativeTyreCue=IsTyreSound(event);
        CVehicleTyreAudio tyreSound;
        if(nativeTyreCue) {
            if(!session.environment.audioSubsystemEnabled||
                (session.environment.vcsAudioServiceSuppressed))continue;
            const bool bike=event.vehicle>=0&&size_t(event.vehicle)<session.runtime.vehicles.size()&&
                session.runtime.vehicles[size_t(event.vehicle)].nativeDefinition.twoWheels();
            tyreSound=ResolveVehicleTyreAudio(*catalog,event,session.vcs(),session.archive.isPsp(),bike,
                vcsAudioRandom);
            sample=tyreSound.sample;
            if(!sample)continue;
        }
        if(nativePlayerDeath&&(!session.environment.audioSubsystemEnabled||
            (session.environment.vcsAudioServiceSuppressed)))continue;
        const auto deathSound=nativePlayerDeath?ResolvePlayerDeathAudio(*catalog,
            session.vcs(),session.archive.isPsp(),vcsAudioRandom):CPlayerDeathAudio{};
        if(nativePlayerDeath) {
            sample=deathSound.sample;
            if(!sample)continue;
        }
        const bool nativeCarjackImpact=IsVehicleCarjackImpactSound(event,session.vcs());
        if(nativeCarjackImpact&&(!session.environment.audioSubsystemEnabled||
            (session.environment.vcsAudioServiceSuppressed)))continue;
        const auto carjackImpact=nativeCarjackImpact?ResolveVehicleCarjackImpactAudio(
            *catalog,event,session.vcs(),session.archive.isPsp(),vcsAudioRandom):
            CCarjackImpactAudio{};
        if(nativeCarjackImpact) {
            sample=carjackImpact.sample;
            if(!sample)continue;
        }
        if (event.type == eSound::VehicleAlarm && event.vehicle >= 0 &&
            size_t(event.vehicle) < session.runtime.vehicles.size()) {
            const auto& definition = session.runtime.vehicles[size_t(event.vehicle)].nativeDefinition;
            sample = definition.hasNativeAudio ? catalog->vcsVehicleSample(definition.hornSample, session.archive.isPsp()) : catalog->vehicleNoise(true,int(session.archive.isPsp()));
        }
        CVehicleDoorAudio doorSound;
        const bool nativeVehicleCue=IsVehicleEntrySound(event.type);
        if(nativeVehicleCue&&(!session.environment.audioSubsystemEnabled||
            (session.environment.vcsAudioServiceSuppressed)))continue;
        if ((event.type==eSound::VehicleDoorOpen||
             event.type==eSound::VehicleDoorClose)&&event.vehicle>=0&&
            size_t(event.vehicle)<session.runtime.vehicles.size()) {
            const auto& definition=session.runtime.vehicles[size_t(event.vehicle)].nativeDefinition;
            doorSound=ResolveVehicleDoorAudio(*catalog,definition,
                event.type==eSound::VehicleDoorOpen,session.archive.isPsp(),
                vcsAudioRandom);
            sample=doorSound.sample;
        }
        if (event.type==eSound::VehicleStarter&&event.vehicle>=0&&
            size_t(event.vehicle)<session.runtime.vehicles.size()) {
            const auto& definition=session.runtime.vehicles[size_t(event.vehicle)].nativeDefinition;
            sample=catalog->vehicleStartSound(definition,int(session.archive.isPsp()));
        }
        bool vocalReaction=false;
        float nativeWeaponPitch=1.0f;
        CMeleeSwingMix swingMix;
        int nativeWeaponId=-1;
        if (!sample&&!nativePedContact) {
            std::string weapon;
            if (event.weapon >= 0 && size_t(event.weapon) < session.runtime.weapons.size()) {
                weapon = session.runtime.weapons[size_t(event.weapon)].name;
                nativeWeaponId=session.runtime.weapons[size_t(event.weapon)].nativeId;
            }
            if(nativeWeaponId>=0&&
                (event.type==eSound::WeaponShot||event.type==eSound::WeaponReload)&&
                !VcsAudioEventAdmitted(session.environment.audioSubsystemEnabled,
                    session.environment.vcsAudioServiceSuppressed))continue;
            if (event.type==eSound::Melee || event.type==eSound::MeleeSwing) {
                if (!session.environment.audioSubsystemEnabled ||
                    (session.environment.vcsAudioServiceSuppressed)) continue;
            }
            if (event.type==eSound::Melee) {
                sample=MeleeContactSample(*catalog,event,session.vcs(),session.archive.isPsp(),
                    nativeWeaponId,(vcsAudioRandom).words[3]);
                if(sample && event.nativePedAudioEvent==0x36) {
                    swingMix=MeleeSwingMix(nativeWeaponId,sample->frequency,audioDistance(session,event.position),
                        vcsAudioRandom,event.nativePedAudioEvent);
                    nativeWeaponPitch=swingMix.pitch;
                }
            }
            if (!sample) {
                const auto matches = catalog->event(event.type, weapon,
                    "", int(session.archive.isPsp()),
                    nativeWeaponId, event.nativePedAudioEvent);
                if (!matches.empty()) {
                    sample = matches[size_t(session.runtime.elapsed * 1000) % matches.size()];
                    vocalReaction=event.type==eSound::Damage;
                    if(event.type==eSound::MeleeSwing) {
                        swingMix=MeleeSwingMix(nativeWeaponId,sample->frequency,audioDistance(session,event.position),
                            vcsAudioRandom,event.nativePedAudioEvent);
                        nativeWeaponPitch=swingMix.pitch;
                    } else
                        nativeWeaponPitch=VcsWeaponPitch(event.type,nativeWeaponId,session.archive.isPsp(),*sample);
                }
            }
        }
        if (!sample) continue;
        float gain = std::clamp(event.volume, 0.0f, 1.0f);
        if(event.type==eSound::MeleeSwing ||
            (event.type==eSound::Melee && event.nativePedAudioEvent==0x36))
            gain*=swingMix.gain;
        else if(grappleScream)gain*=GrappleScreamGain(event.speaker,audioDistance(session,event.position));
        else if(dismembermentScream)gain*=DismembermentScreamGain(audioDistance(session,event.position));
        else if(nativePlayerDeath)gain*=PlayerDeathSoundGain(deathSound,audioDistance(session,event.position));
        else if(nativeCarjackImpact)gain*=VehicleCarjackImpactGain(carjackImpact,audioDistance(session,event.position));
        else if(nativePedContact)gain*=VcsPedContactGain(pedContact.native,audioDistance(session,event.position));
        else if(doorSound.sample)gain*=VehicleDoorSoundGain(doorSound,audioDistance(session,event.position));
        else if(event.type==eSound::VehicleStarter&&session.archive.isPsp())
            gain*=VehicleStarterSoundGain(true,true,audioDistance(session,event.position));
        else if(tyreSound.sample)gain*=VehicleTyreSoundGain(tyreSound,audioDistance(session,event.position));
        else if (event.positioned) gain *= std::clamp(1.0f-audioDistance(session,event.position)/75.0f,0.0f,1.0f);
        if(gain<=0)continue;
        if(event.severedHeadVoice) {
            if(severedVoices.count(event.speakerIdentity))continue;
            const float balance=balanceAt(event.position);
            auto voice=std::make_unique<ContinuousVoice>();
            voice->outputSlot=output->attachContinuous(voice->stream);
            if(voice->outputSlot>=output->streams.size())continue;
            CSeveredVoicePlayback parts;
            parts.hasVoice=screamSample!=nullptr;
            if(boxSample) {
                const uint32_t variation=uint32_t(event.speakerIdentity)^session.environment.gameMilliseconds;
                const auto box = VcsScriptSound(81, variation);
                parts.boxBank=boxSample->bankPath;
                parts.boxSlot=boxSample->slot;
                parts.boxRate=box.frequency;
                parts.boxGain=box.volume;
            }
            voice->stream.start(sample->bankPath,0,false,sample->slot,eFrontendAmbience::None,0,
                &event,balance,std::move(parts));
            voice->stream.worldReverb=false;
            voice->stream.controls(true,false,gain);
            severedVoices.emplace(event.speakerIdentity,std::move(voice));
            continue;
        }
        const bool nativeWeaponLoop =
            VcsWeaponEvent(event.type,nativeWeaponId,session.archive.isPsp()).looping&&
                sample->nativeVcsBank==0&&sample->psp==session.archive.isPsp()&&
                sample->slot==VcsWeaponEvent(event.type,nativeWeaponId,session.archive.isPsp()).sample;
        if(nativeWeaponLoop) {
            if(!session.environment.audioSubsystemEnabled||(session.environment.vcsAudioServiceSuppressed)||
                session.environment.cutscene.playing)continue;
            auto voice=std::find_if(weaponLoopVoices.begin(),weaponLoopVoices.end(),[&](const auto& entry) {
                return entry&&entry->state.matches(event.speakerIdentity,event.speaker);
            });
            if(voice==weaponLoopVoices.end())voice=std::find_if(weaponLoopVoices.begin(),weaponLoopVoices.end(),
                [](const auto& entry){return !entry;});
            if(voice==weaponLoopVoices.end())continue;
            if(!*voice) {
                *voice=std::make_unique<WeaponLoopVoice>();
                (*voice)->outputSlot=output->attachContinuous((*voice)->stream);
                if((*voice)->outputSlot>=output->streams.size()) {voice->reset();continue;}
                (*voice)->stream.start(sample->bankPath,0,true,sample->slot);
            }
            const float interval=session.runtime.weapons[size_t(event.weapon)].interval;
            (*voice)->state.refresh(event.speakerIdentity,event.speaker,session.runtime.elapsed,interval);
            (*voice)->stream.controls(true,paused,gain);
            continue;
        }
        auto stream=grappleScream?stopGrappleVoice(event.speakerIdentity):effectStreams.end();
        if(stream==effectStreams.end())stream=std::find_if(effectStreams.begin(),effectStreams.end(),[](const auto& item) {
            return !item->worker.joinable()||item->finished||item->failed;
        });
        const int priority=nativeCarjackImpact?3:EffectSoundPriority(event.type);
        if(stream==effectStreams.end()&&(characterScream||nativeVehicleCue||nativeCarjackImpact)) {
            for(auto candidate=effectStreams.begin();candidate!=effectStreams.end();++candidate) {
                if((*candidate)->grappleScream||(*candidate)->effectPriority>priority)continue;
                if(stream==effectStreams.end()||(*candidate)->effectPriority<(*stream)->effectPriority)
                    stream=candidate;
            }
        }
        if(stream==effectStreams.end())continue;
        if(grappleScream)interruptSpeech(event);
        (*stream)->start(sample->bankPath,0,false,sample->slot);
        if(characterScream) {
            (*stream)->reactionSpeaker=event.speakerIdentity;
            (*stream)->grappleScream=grappleScream;
            if(grappleScream&&event.speaker>=0)(*stream)->stereoBalance=balanceAt(event.position);
        }
        (*stream)->worldReverb.store(!grappleScream,std::memory_order_relaxed);
        (*stream)->effectPriority=priority;
        if(nativePlayerDeath)(*stream)->pitch=deathSound.pitch;
        else if(nativeCarjackImpact)(*stream)->pitch=carjackImpact.pitch;
        else if(nativePedContact)(*stream)->pitch=pedContact.pitch;
        else if(doorSound.sample)(*stream)->pitch=doorSound.pitch;
        else if(tyreSound.sample)(*stream)->pitch=tyreSound.pitch;
        else (*stream)->pitch=nativeWeaponPitch;
        (*stream)->controls(true, paused, gain);
    }
    synchronizeCharacterSpeech(session);
    if(!session.environment.audioSubsystemEnabled)return;
    for(const auto& event:scriptEvents) {
        if(event.frontend&&!session.environment.frontendAudioEnabled)continue;
        const bool sharedFrontend=event.frontend&&
            VcsFrontendUsesAudioRandom(event.id);
        auto definition=sharedFrontend?VcsPrepareSharedFrontendSound(event.id,vcsAudioRandom,event.frontendParameter):
            event.resprayGarageDoor?ResprayDoorSound(session.vcs(),event.id):
            event.vcsVehicle039a?Vcs039aVehicleSound(vcsAudioRandom):
            event.vcsVehicleAudioEvent>=0?VcsSuspensionScriptSound(uint16_t(event.vcsVehicleAudioEvent),vcsAudioRandom):
            MissionEventSound(session.vcs(),event.id,event.frontend,
                uint32_t(session.environment.gameMilliseconds),session.runtime.groundSurface);
        if(sharedFrontend) {
            const auto* source=catalog->vcsSharedSample(definition.bank,size_t(definition.sample),session.archive.isPsp());
            VcsFinishSharedFrontendSound(definition,event.id,vcsAudioRandom,source?source->frequency:0);
        }
        if(!event.frontend&&!event.vcsVehicle039a&&event.vcsVehicleAudioEvent<0&&
            VcsScriptSoundUsesAudioRandom(event.id)) {
            VcsPrepareScriptAudioRandom(definition,event.id,vcsAudioRandom);
            const auto* source=definition.sample>=0?catalog->vcsSharedSample(definition.bank,size_t(definition.sample),session.archive.isPsp()):nullptr;
            VcsApplyScriptAudioRandom(definition,event.id,vcsAudioRandom,source?source->frequency:0);
        }
        if(definition.nativeSilent || session.suppressOpeningGate(event))continue;
        const CNativeSoundSample* sample=definition.sampleName?
            catalog->namedVehicleSample(definition.sampleName):
            definition.sample < 0 ? nullptr : catalog->vcsSharedSample(definition.bank, size_t(definition.sample), session.archive.isPsp());
        if(!sample)continue;
        auto stream=std::find_if(effectStreams.begin(),effectStreams.end(),[](const auto& entry) {
            return !entry->worker.joinable()||entry->finished||entry->failed;
        });
        // # Native processing still advances later event state when all output voices are occupied.
        if(stream==effectStreams.end())continue;
        const float distance=audioDistance(session,{event.position[0],event.position[1],event.position[2]});
        const float gain=ScriptSoundGain(definition,distance);
        if(gain<=0)continue;
        (*stream)->start(sample->bankPath,0,false,sample->slot,
            event.frontend&&(event.id==196||event.id==197||event.id==198)?
                eFrontendAmbience::Menu:eFrontendAmbience::None,
            event.frontend ? event.id : 0);
        (*stream)->worldReverb.store(!event.frontend,std::memory_order_relaxed);
        if(definition.frequency>0&&sample->frequency>0)
            (*stream)->pitch=definition.frequency/float(sample->frequency);
        else (*stream)->pitch=1.0f;
        (*stream)->controls(true,paused&&!event.frontend,gain);
    }
}

void CLinuxAudio::stopRadio(uint32_t gameMilliseconds) {
    radioBroadcast.cancelRetune();
    if (!stationHeldForNews && (radio->started || radio->finished))
        radioBroadcast.remember(radioChannel == UserTracksChannel ? 111 : radioChannel,
            radio->milliseconds, gameMilliseconds);
    radio->stop();
    radioChannel = -1;
    radioPath.clear();
    radioRestarted = false;
    stationHeldForNews = false;
}

int32_t CLinuxAudio::savedRadioChannelPosition(int32_t channel, bool psp) const {
    return radioBroadcast.savedPosition(channel,psp);
}

void CLinuxAudio::discoverRadio(const CLinuxSession& session) {
    if (radioRoot == session.gameRoot()) return;
    radioRoot = session.gameRoot();
#ifdef REVCS_HAS_COMPRESSED_AUDIO
    constexpr bool compressedAudio = true;
#else
    constexpr bool compressedAudio = false;
#endif
    radioStations = LinuxDiscoverRadio(radioRoot, session.vcs(), &policeRadioPath,
        session.archive.isPsp(), compressedAudio);
    if (!userTracksRoot.empty()) {
        std::error_code error;
        std::filesystem::create_directories(GameUserDirectory(userTracksRoot) / "User Tracks", error);
    }
    userTracks = PortableUserTracks(userTracksRoot, compressedAudio);
    userTrackShuffleSeed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    ShuffleUserTracks(userTracks, lastUserTrack, ++userTrackShuffleSeed);
    nextUserTrack = userTrackFailures = 0;
    if (!userTracks.empty())
        radioStations.push_back({{"usertracks", "User Tracks"}, {}, UserTracksChannel});
}

void CLinuxAudio::setUserTracksRoot(const std::filesystem::path& documents) {
    if (userTracksRoot == documents) return;
    userTracksRoot = documents;
    radioRoot.clear();
}

size_t CLinuxAudio::rescanUserTracks(CLinuxSession& session) {
    const int vehicle = session.runtime.occupiedVehicle;
    std::string selected;
    bool hadVehicle = vehicle >= 0 && size_t(vehicle) < session.runtime.vehicles.size();
    if (hadVehicle) {
        const int index = session.runtime.vehicles[size_t(vehicle)].radioStation;
        if (index >= 0 && size_t(index) < radioStations.size()) selected = radioStations[size_t(index)].info.key;
    }
    radioRoot.clear();
    discoverRadio(session);
    if (hadVehicle) {
        auto& selection = session.runtime.vehicles[size_t(vehicle)].radioStation;
        const auto it = std::find_if(radioStations.begin(), radioStations.end(),
            [&](const auto& station) { return station.info.key == selected; });
        selection = it == radioStations.end() ? int(radioStations.size()) : int(it - radioStations.begin());
        if (selected == "usertracks" && it == radioStations.end()) startVehicleRadio(session, selection);
    }
    return userTracks.size();
}

void CLinuxAudio::startNextUserTrack() {
    if (userTracks.empty()) return;
    if (nextUserTrack >= userTracks.size()) {
        ShuffleUserTracks(userTracks, lastUserTrack, ++userTrackShuffleSeed);
        nextUserTrack = 0;
    }
    lastUserTrack = userTracks[nextUserTrack++];
    radio->start(lastUserTrack, 0, false);
}

void CLinuxAudio::startVehicleRadio(CLinuxSession& session, int selection, int sourceVehicle) {
    const int vehicle = sourceVehicle >= 0 ? sourceVehicle : session.runtime.occupiedVehicle;
    if (vehicle < 0 || size_t(vehicle) >= session.runtime.vehicles.size()) return;
    auto& runtime = session.runtime;
    auto& car = runtime.vehicles[size_t(vehicle)];
    // # Manual and frontend tuning can run before this frame's occupancy update.
    if (VehicleUsesPoliceRadio(runtime, car)) {
        car.radioStation = ExteriorPoliceStation;
        radioVehicle = vehicle;
        stopRadio(session.environment.gameMilliseconds);
        radioScripted = false;
        radioChannel = PoliceRadioChannel(session.vcs());
        runtime.radioPopupTime = 0;
        runtime.radioStationStem = "police";
        runtime.radioStationLabel = "Police Radio";
        if (policeRadioPath.empty()) {
            radio->status("The police radio audio file was not found in AUDIO/MUSIC.");
            return;
        }
        radio->start(policeRadioPath, radioBroadcast.position(radioChannel, session.vcs(),
            session.environment.gameMilliseconds, policeRadioPath, session.archive.isPsp()), true);
        radioPath = policeRadioPath;
        return;
    }
    selection = std::clamp(selection, 0, int(radioStations.size()));
    car.radioStation = selection;
    radioVehicle = vehicle;
    stopRadio(session.environment.gameMilliseconds);
    runtime.radioPopupTime = vehicle == runtime.occupiedVehicle ? 3.0f : 0.0f;
    if (size_t(selection) >= radioStations.size()) {
        runtime.radioStationStem.clear();
        runtime.radioStationLabel = "Radio Off";
        radio->status("Radio off.");
        return;
    }
    const auto& station = radioStations[size_t(selection)];
    radioChannel = station.channel;
    runtime.radioStationStem = station.info.key;
    runtime.radioStationLabel = station.info.label;
    if (radioChannel == UserTracksChannel) {
        userTrackFailures = 0;
        if (session.archive.isPsp() && session.environment.radioBulletin.resuming() &&
            std::find(userTracks.begin(), userTracks.end(), lastUserTrack) != userTracks.end()) {
            radio->start(lastUserTrack, radioBroadcast.stations[111].milliseconds / 1000.0, false);
        } else startNextUserTrack();
        return;
    }
    radioPath = station.path;
    const double position = radioBroadcast.position(station.channel, session.vcs(),
        session.environment.gameMilliseconds, station.path, session.archive.isPsp());
    radio->start(station.path, position, true);
}

void CLinuxAudio::setFrontendVolumes(int music,int effects) {
    output->musicVolume=std::clamp(music,0,127);
    output->effectsVolume=std::clamp(effects,0,127);
}
bool CLinuxAudio::hasFrontendUserTracks(const CLinuxSession& session) {
    discoverRadio(session);
    return !userTracks.empty();
}
void CLinuxAudio::selectFrontendStation(CLinuxSession& session,int station,bool customTracks) {
    discoverRadio(session);
    if(radioScripted||session.environment.radioBulletin.active||OccupiedVehicleUsesPoliceRadio(session.runtime))return;
    const int channel=customTracks?UserTracksChannel:station;
    const auto found=std::find_if(radioStations.begin(),radioStations.end(),
        [channel](const auto& candidate){return candidate.channel==channel;});
    startVehicleRadio(session,int(found-radioStations.begin()));
}

void CLinuxAudio::cycleRadio(CLinuxSession& session, int direction) {
    const int vehicle = session.runtime.occupiedVehicle;
    if (radioScripted || session.environment.radioBulletin.active || OccupiedVehicleUsesPoliceRadio(session.runtime) ||
        vehicle < 0 || size_t(vehicle) >= session.runtime.vehicles.size() ||
        session.environment.cutscene.playing || session.paused || session.runtime.paused ||
        session.runtime.pauseMenu) return;
    discoverRadio(session);
    const int current = session.runtime.vehicles[size_t(vehicle)].radioStation;
    const int selection = LinuxRadioSelection(current, direction, radioStations.size());
    session.runtime.soundEvents.emplace_back(eSound::RadioSwitch);
    startVehicleRadio(session, selection);
}

bool CLinuxAudio::synchronizeNews(CLinuxSession& session, bool eligible, bool paused, float volume) {
    auto& bulletin = session.environment.radioBulletin;
    if (newsStream >= 0 && (!bulletin.active || newsStream != bulletin.stream)) {
        news->stop();
        newsStream = -1;
    }
    if (newsStream >= 0 && (news->finished || news->failed)) {
        if (news->failed) missionDiagnostic = news->status();
        news->stop();
        newsStream = -1;
        bulletin.finish();
    }
    if (newsStream >= 0 && news->started)
        bulletin.resumeMilliseconds = uint32_t(std::min<uint64_t>(news->milliseconds.load(), UINT32_MAX));
    if (newsStream < 0 && bulletin.active) bulletin.interrupt(bulletin.resumeMilliseconds);
    if (!eligible) {
        if (newsStream >= 0) {
            bulletin.interrupt(bulletin.resumeMilliseconds);
            news->stop();
            newsStream = -1;
        }
        return false;
    }
    if (newsStream < 0 && bulletin.pending() && !paused) {
        const char* stem = VcsMusicStreamStem(bulletin.stream, session.archive.isPsp());
        const auto path = stem ? findStream(session, {stem}) : std::filesystem::path{};
        if (path.empty()) {
            missionDiagnostic = "Radio news audio file missing for stream " + std::to_string(bulletin.stream);
            bulletin.finish();
            return false;
        }
        news->start(path, bulletin.resumeMilliseconds / 1000.0, false);
        bulletin.start();
        newsStream = bulletin.stream;
    }
    if (newsStream < 0) return false;
    news->controls(true, paused, volume);
    return true;
}

void CLinuxAudio::synchronizeRadio(CLinuxSession& session) {
    auto& world = session.environment;
    const int vehicle = session.runtime.occupiedVehicle;
    const bool ps2Vcs = !session.archive.isPsp();
    const int attached = ps2Vcs ? VcsRadio::attachedRadioVehicle(session.runtime, world) : -1;
    const int listener = attached >= 0 ? attached : session.runtime.occupiedVehicle;
    const bool police = attached >= 0 ?
        VehicleUsesPoliceRadio(session.runtime, session.runtime.vehicles[size_t(attached)]) :
        OccupiedVehicleUsesPoliceRadio(session.runtime);
    if (police) {
        world.radioChannelChanged = false;
        if (radioScripted) {
            stopRadio(world.gameMilliseconds);
            radioScripted = false;
            radioVehicle = -1;
        }
    }
    if (session.archive.isPsp() && session.pspPreferences.customTracks)
        world.radioChannelChanged = false;
    if (ps2Vcs && !radioBroadcast.initializedPs2) {
        discoverRadio(session);
        radioBroadcast.initializePs2([&] { return world.nextNativeRandom(); }, [&](unsigned channel)->uint64_t {
            for (const auto& station : radioStations)
                if (station.channel == int(channel)) return RadioSourceInfo(station.path, false).length;
            return 0;
        });
    }
    if (world.radioChannelChanged) radioBroadcast.cancelRetune();
    if (const auto resume = radioBroadcast.serviceRetune(listener, session.paused || session.runtime.paused ||
        session.runtime.pauseMenu || world.vcsAudioServiceSuppressed, world.gameMilliseconds))
        radio->start(radioPath, *resume, true);
    if (world.radioChannelChanged && !world.radioBulletin.active) {
        world.radioChannelChanged = false;
        const unsigned channel = uint8_t(world.radioChannel);
        if (ps2Vcs && listener < 0) {
            radioScripted = false;
            radioBroadcast.rememberScript(int(channel), world.radioPosition, world.gameMilliseconds, false);
        } else if (const char* key = RadioChannelKey(int(channel), session.vcs())) {
            const int playingChannel = radio->playing() && !stationHeldForNews ? radioChannel : -1;
            stopRadio(session.environment.gameMilliseconds);
            radioScripted = false;
            radioVehicle = -1;
            discoverRadio(session);
            const auto station = std::find_if(radioStations.begin(), radioStations.end(),
                [&](const auto& value) { return value.channel == int(channel); });
            const auto path = station != radioStations.end() ? station->path : findStream(session, {key});
            if (path.empty()) radio->status("Radio audio file not found: " + std::string(key));
            else {
                radioChannel = int32_t(channel);
                radioScripted = attached < 0 && (world.cutscene.playing || world.camera.cutsceneOwned ||
                    world.widescreen || session.runtime.occupiedVehicle < 0);
                radioClearSeen = world.cutscene.clearRequest;
                radioStartSeen = world.cutscene.startRequest;
                const bool tuneNow = radioBroadcast.tuneScript(int(channel), world.radioPosition,
                    world.gameMilliseconds, session.archive.isPsp(), path, playingChannel, listener);
                const double position =
                    radioBroadcast.position(int(channel), session.vcs(), world.gameMilliseconds, path,
                        session.archive.isPsp());
                if (tuneNow) radio->start(path, position, true);
                radioPath = path;
                if (!radioScripted) {
                    radioVehicle = listener;
                    if (radioVehicle >= 0 && size_t(radioVehicle) < session.runtime.vehicles.size())
                        session.runtime.vehicles[size_t(radioVehicle)].radioStation = int(station-radioStations.begin());
                }
                session.runtime.radioStationStem = key;
                session.runtime.radioStationLabel = RadioStationInfo(key, session.vcs()).label;
            }
        } else if (channel == unsigned(9)) {
            stopRadio(session.environment.gameMilliseconds);
            radioScripted = false;
            session.runtime.radioStationStem.clear();
            session.runtime.radioStationLabel = "Radio Off";
            const int vehicle = listener;
            if (vehicle >= 0 && size_t(vehicle) < session.runtime.vehicles.size()) {
                discoverRadio(session);
                session.runtime.vehicles[size_t(vehicle)].radioStation = int(radioStations.size());
                radioVehicle = vehicle;
            }
            radio->status("Radio off.");
        } else if (channel != 255) radio->status("reVCS does not support this radio station: " + std::to_string(channel));
    }
    if (radioScripted && (world.cutscene.clearRequest != radioClearSeen ||
        world.cutscene.startRequest != radioStartSeen)) {
        stopRadio(session.environment.gameMilliseconds);
        radioScripted = false;
        radioVehicle = -1;
        radio->status({});
    }
    const bool driving = vehicle >= 0 && size_t(vehicle) < session.runtime.vehicles.size() &&
        !world.cutscene.playing && !world.camera.cutsceneOwned && !world.widescreen;
    const int source = driving || attached >= 0 ? listener : -1;
    if (!driving) {
        session.runtime.radioPopupTime = 0.0f;
    }
    if (!radioScripted && source < 0 && radioVehicle >= 0) {
        stopRadio(session.environment.gameMilliseconds);
        radioVehicle = -1;
        session.runtime.radioPopupTime = 0;
    }
    const bool policeChannel = radioChannel == PoliceRadioChannel(session.vcs());
    const bool sourcePolice = driving ? police : source >= 0 &&
        VehicleUsesPoliceRadio(session.runtime, session.runtime.vehicles[size_t(source)]);
    const bool interrupted = session.paused || session.runtime.paused || session.runtime.pauseMenu;
    bool speech = voice->playing();
    for (size_t index = 0; index < missionStreams.size(); ++index)
        speech = speech || (world.audioSlots[index].playFlag && missionStreams[index]->playing());
    const float fade = world.musicDoesFade ? 1.0f - std::clamp(world.fadeAlpha, 0.0f, 1.0f) : 1.0f;
    const float volume = session.runtime.sounds && session.runtime.radioEnabled &&
        world.frontendAudioEnabled && world.radioEnabled ?
        fade * (speech ? 20.0f / 127.0f : 1.0f) : 0;
    if (!radioScripted && source >= 0 && (radioVehicle != source || sourcePolice != policeChannel)) {
        discoverRadio(session);
        int selection = session.runtime.vehicles[size_t(source)].radioStation;
        if(selection<0&&(driving||attached>=0)&&!sourcePolice) {
            const auto& definition=session.runtime.vehicles[size_t(source)].nativeDefinition;
            const int initial=session.runtime.vehicles[size_t(source)].initialRadioChannel;
            int channel=initial>=0?initial:VcsRadio::vehicleStation(int32_t(definition.modelId),
                definition.nativeRadioStation,[&] {return world.nextNativeRandom();});
            if(session.archive.isPsp()&&session.pspPreferences.customTracks&&!userTracks.empty())
                channel=UserTracksChannel;
            else if(channel==111&&session.archive.isPsp())channel=session.pspPreferences.station;
            const auto found=std::find_if(radioStations.begin(),radioStations.end(),
                [channel](const auto& candidate){return candidate.channel==channel;});
            selection=int(found-radioStations.begin());
        }
        if (selection < 0) selection = radioStations.empty() ? 0 : source % int(radioStations.size());
        startVehicleRadio(session, selection, source);
    }
    if (radioChannel == UserTracksChannel && !interrupted && (radio->finished || radio->failed)) {
        if (radio->failed) ++userTrackFailures; else userTrackFailures = 0;
        if (userTrackFailures >= userTracks.size()) {
            radio->stop();
            radio->status("No playable User Tracks were found. Rescan after adding supported music files.");
            radioChannel = -1;
        } else startNextUserTrack();
    }
    if (!stationHeldForNews && !radioPath.empty() && VcsRadio::restartStoppedStream(
        radioChannel, radio->finished || (radio->failed && (!ps2Vcs || radio->started)),
        interrupted, world.radioChannelChanged, radioRestarted)) {
        radioBroadcast.remember(radioChannel,0,world.gameMilliseconds);
        radioRestarted = true;
        radio->start(radioPath,0,true);
    }
    const bool newsStation = (radioChannel >= 0 && radioChannel < 9) ||
        (session.archive.isPsp() && radioChannel == UserTracksChannel);
    const bool hearsBroadcast = driving && world.inVehicle;
    const bool newsEligible = hearsBroadcast && newsStation && !radioScripted &&
        world.health > 0 && !session.runtime.busted && world.frontendAudioEnabled && world.radioEnabled &&
        session.runtime.radioEnabled && missionTuneStream < 0 &&
        VcsRadio::vehicleHasRadio(int32_t(session.runtime.vehicles[size_t(source)].nativeDefinition.modelId));
    const bool newsPlaying = synchronizeNews(session, newsEligible, interrupted, volume);
    if (newsPlaying && !stationHeldForNews && radioChannel != UserTracksChannel && !radioPath.empty()) {
        if (radio->started)
            radioBroadcast.remember(radioChannel, radio->milliseconds, world.gameMilliseconds);
        radio->stop();
        stationHeldForNews = true;
    } else if (!newsPlaying && stationHeldForNews) {
        stationHeldForNews = false;
        const double position = radioBroadcast.position(radioChannel, true, world.gameMilliseconds,
            radioPath, session.archive.isPsp());
        radio->start(radioPath, position, true);
    }
    const bool pauseUserTrack = newsPlaying && radioChannel == UserTracksChannel;
    radio->controls(radioChannel >= 0 && !stationHeldForNews, interrupted || pauseUserTrack, volume);
}

void CLinuxAudio::serviceNativeVcsAudio(CLinuxSession& session) {
    if(!session.active())return;
    auto& world=session.environment;
    vcsAudioRandom.service([&world] {return world.nextNativeRandom();},world.vcsAudioServiceSuppressed);
}

void CLinuxAudio::synchronize(CLinuxSession& session) {
    // # Until retail acoustic zones are mapped, use the active VCS interior as a conservative approximation for world-sound hall reverb.
    output->requestedHallArea.store(session.active()&&
        session.environment.audioSubsystemEnabled&&session.runtime.visibleArea>0?
        int(session.runtime.visibleArea):0,std::memory_order_relaxed);
    const bool nativePsp=session.archive.isPsp();
    setFrontendVolumes(nativePsp?session.pspPreferences.music:127,nativePsp?session.pspPreferences.effects:127);
    if(session.active()) {
        vcsAudioRandom.initialize();
    }
    if (!session.active() || !session.environment.audioSubsystemEnabled) {
        if (voice->worker.joinable() || radio->worker.joinable() || news->worker.joinable() || scriptMusic->worker.joinable() || missionTune->worker.joinable() ||
            rainAmbienceVoice||std::any_of(ambienceVoices.begin(),ambienceVoices.end(),[](const auto& stream){return bool(stream);})||
            std::any_of(weaponLoopVoices.begin(),weaponLoopVoices.end(),[](const auto& stream){return bool(stream);})||
            !currentPath.empty()) stopPlayback(!session.active());
        missionDiagnostic.clear();
        return;
    }
    missionDiagnostic.clear();
    loadCatalog(session);
    const std::weak_ptr<CNativeAudioCatalog> nativeCatalog = catalog;
    session.environment.continuousSoundAvailable = [nativeCatalog, psp = session.archive.isPsp()](uint16_t id) {
        const auto available = nativeCatalog.lock();
        if (!available) return false;
        const auto definition = VcsContinuousSound(id);
        return !definition.nativeSilent && definition.sample >= 0 &&
            available->vcsSharedSample(definition.bank,size_t(definition.sample),psp);
    };
    if (enabled && !output->open()) missionDiagnostic = output->error;
    const auto& scene = session.environment.cutscene;
    const auto startCutsceneVoice = [&](uint32_t startMilliseconds) {
        voice->start(currentPath, startMilliseconds / 1000.0);
    };
    if (scene.clearRequest != clearSeen) {
        voice->stop();
        currentPath.clear();
        clearSeen = scene.clearRequest;
        loadSeen = UINT32_MAX;
        startSeen = scene.startRequest;
        sceneWasPlaying = false;
        cutsceneClock.reset();
    }
    if (scene.loaded && scene.loadRequest != loadSeen) {
        loadSeen = scene.loadRequest;
        currentPath = findVoice(session);
        if (!currentPath.empty()) {
            voice->controls(false, session.paused || session.runtime.paused || session.runtime.pauseMenu,
                session.runtime.sounds ? 1.0f : 0.0f);
            startCutsceneVoice(scene.elapsedMilliseconds);
            cutsceneClock.reset(scene.elapsedMilliseconds);
        }
        else {
            voice->stop();
            voice->failed = true;
            voice->status("Cutscene audio file not found for " + scene.name + ".");
        }
    }
    if (scene.startRequest != startSeen) {
        startSeen = scene.startRequest;
        if (!currentPath.empty() && (voice->started || voice->finished || voice->failed)) startCutsceneVoice(0);
        cutsceneClock.reset();
    }
    voice->controls(scene.playing && !cutsceneClock.fallbackActive(),
        session.paused || session.runtime.paused || session.runtime.pauseMenu,
        session.runtime.sounds ? 1.0f : 0.0f);
    if (sceneWasPlaying && !scene.playing) voice->stop();
    sceneWasPlaying = scene.playing;
    if (scene.loaded && voice->failed) missionDiagnostic = voice->status();
    synchronizeMission(session);
    synchronizeMissionTune(session);
    synchronizeScriptMusic(session);
    synchronizeRadio(session);
    synchronizeAmbience(session);
    synchronizeVehicles(session);
    synchronizeWaterCannonSounds(session);
    synchronizePoliceHeliSounds(session);
    synchronizeContinuousSounds(session);
    synchronizeEffects(session);
}

void CLinuxAudio::advanceSilently(float seconds) {
    if ((enabled && (!output->attempted || output->device)) ||
        !std::isfinite(seconds) || seconds <= 0) return;
    silentSampleRemainder += double(seconds) * output->outputRate;
    size_t frames = size_t(silentSampleRemainder);
    silentSampleRemainder -= double(frames);
    std::array<int16_t,2048> discarded{};
    while (frames) {
        const size_t count = std::min(frames, discarded.size() / 2);
        discarded.fill(0);
        for (auto* stream : output->streams) if (stream) stream->mix(discarded.data(), count * 2);
        frames -= count;
    }
}

uint32_t CLinuxAudio::advance(uint32_t wallMilliseconds, bool paused) {
    const uint32_t elapsed = cutsceneClock.advance(wallMilliseconds, enabled && output->device,
        !currentPath.empty(), voice->requested, paused || (voice->requested && voice->paused), voice->failed,
        voice->started, voice->finished, voice->milliseconds);
    if (cutsceneClock.fallbackActive()) {
        // # A late decoder or a stalled device must not resume old dialogue after the scene has switched to its independent clock.
        voice->controls(false, voice->paused, 0.0f);
    }
    return elapsed;
}

