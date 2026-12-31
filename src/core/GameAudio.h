// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static CVector GameAudioListener() {
    {
        if(gCamera.initialized)return gCamera.eye;
        const auto& camera=gMissionEnvironment.camera;
        if(camera.active&&camera.positionSet)return {camera.x,camera.y,camera.z};
    }
    return {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
}

static float GameAudioBalance(const CVector& point) {
    if(!gCamera.initialized)return 0.0f;
    const auto listener=GameAudioListener();
    return VcsSeveredVoice::pan(point.x-listener.x,point.y-listener.y,
        gCamera.target.x-gCamera.eye.x,gCamera.target.y-gCamera.eye.y);
}

static float GameAudioDistance(const CVector& point) {
    const auto listener=GameAudioListener();
    const float x=point.x-listener.x,y=point.y-listener.y,z=point.z-listener.z;
    return VcsAudioDistance(x,y,z);
}

static void updateVcsPlayTestScriptMusic() {
    auto& voice=gScriptMusicVoice;
    const auto selection=!gActive?CScriptMusicSelection{}:SelectScriptMusic(gMissionEnvironment.musicEmitters,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ});
    if(selection.stream!=gScriptMusicStream) {
        voice.load.reset();voice.player->close();voice.path.clear();voice.attempted=false;
        gScriptMusicStream=selection.stream;
    }
    if(selection.stream<0)return;
    const bool audible=gRuntime.sounds&&!gRuntime.paused&&
        !gRuntime.pauseMenu&&!gDebugMenuOpen&&!gCutsceneActive&&
        !gMissionEnvironment.cutscene.playing&&!gMissionPassedTune;
    voice.gain=audible?selection.gain*GameMusicFadeGain():0;
    if(!voice.attempted) {
        voice.attempted=true;
        const char* stem=VcsMusicStreamStem(selection.stream,gDtzArchive.isPsp());
        if(stem)for(const auto& asset:gRetailAssets.files) {
            auto name=std::filesystem::path(asset.path).stem().string();
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(name!=stem)continue;
            if(voice.path.empty()||std::filesystem::path(asset.path).extension()==L".VB"||
                std::filesystem::path(asset.path).extension()==L".vb")voice.path=asset.path;
        }
        if(voice.path.empty()) {
            gSoundStatus="Script music stream unavailable: "+
                (stem?std::string(stem):std::to_string(selection.stream));
        } else {
            auto job=std::make_shared<CRadioLoad>();voice.load=job;
            const auto path=voice.path;
            const int32_t position=selection.stream>=0&&
                size_t(selection.stream)<gMissionEnvironment.scriptMusicStartPositions.size()?
                gMissionEnvironment.scriptMusicStartPositions[size_t(selection.stream)]:0;
            const double startSeconds=RadioScriptPositionSeconds(position,gMissionVm.vcs,
                gDtzArchive.isPsp());
            std::thread([job,path,startSeconds]() {
                const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
                std::unique_ptr<CMediaFile> player;std::string error;bool loaded=false;
                try {
                    player=CMediaFile::gameAudioPlayer();
                    loaded=player->loadRadioStream(path,error,startSeconds)&&!player->clips().empty();
                } catch(const std::exception& exception) {error=exception.what();}
                catch(...) {error="Script music decoder failed.";}
                {
                    std::lock_guard<std::mutex> lock(job->mutex);
                    if(loaded)job->player=std::move(player);
                    job->error=error;job->ready=true;
                }
                if(SUCCEEDED(com))CoUninitialize();
            }).detach();
        }
    }
    if(voice.load) {
        auto job=voice.load;std::lock_guard<std::mutex> lock(job->mutex);
        if(job->ready) {
            if(job->player) {
                voice.player=std::move(job->player);voice.player->setPlaybackGain(voice.gain);
                std::string error;if(!voice.player->play(error))gSoundStatus="Script music: "+error;
            } else gSoundStatus="Script music: "+job->error;
            voice.load.reset();
        }
    }
    voice.player->setPlaybackGain(voice.gain);
    voice.player->setPlaybackPaused(gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen);
    const auto error=voice.player->radioPlaybackError();
    if(!error.empty())gSoundStatus="Script music: "+error;
}

#include "src/audio/ExteriorAmbience.h"

static void updateVcsPlayTestAmbience(float seconds) {
    if (!gActive) {
        if(gRainAmbience)gRainAmbience->cancelled=true;
        gRainAmbience.reset();
        for (auto& voice : gAmbience) {
            voice.load.reset();
            voice.player->close();
            voice.attempted = false;
            voice.gain = 0;
        }
        return;
    }
    const bool outside = gRuntime.visibleArea == 0;
    gAmbientProbe = outside ? gAmbientProbe - seconds : 0.0f;
    if (outside && gAmbientProbe <= 0) {
        gAmbientProbe = 0.5f;
        const auto ambience=ProbeExteriorAmbience(gDtzArchive.nativeWorld(),
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ});
        gWaterMix=ambience.water;
        gExteriorMix=ambience.exterior;
    }
    const bool audible = gRuntime.sounds && !gRuntime.paused &&
        !gMissionEnvironment.cutscene.playing && outside;
    const auto gains=ExteriorAmbienceGains({gWaterMix,gExteriorMix},audible,
        gRuntime.occupiedVehicle>=0);
    for (size_t index = 0; index < gAmbience.size(); ++index) {
        auto& voice = gAmbience[index];
        const float target = gains[index];
        voice.gain += (target - voice.gain) * std::clamp(seconds * 2.0f, 0.0f, 1.0f);
        if (!outside && voice.gain < 1.0f / 32768.0f) voice.gain = 0.0f;
        if (outside && !voice.attempted && !voice.path.empty()) {
            voice.attempted = true;
            auto job = std::make_shared<CRadioLoad>();
            voice.load = job;
            const auto path = voice.path;
            std::thread([job, path]() {
                const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                std::string error;
                std::unique_ptr<CMediaFile> player;
                bool loaded=false;
                try {
                    player=CMediaFile::gameAudioPlayer();
                    loaded=player->loadRadioStream(path,error)&&!player->clips().empty();
                } catch(const std::exception& exception) {
                    error="Ambience decoder failed: "+std::string(exception.what());
                } catch(...) {
                    error="Ambience decoder reported an unexpected failure.";
                }
                {
                    std::lock_guard<std::mutex> lock(job->mutex);
                    if (loaded) job->player = std::move(player);
                    job->error = error;
                    job->ready = true;
                }
                if (SUCCEEDED(com)) CoUninitialize();
            }).detach();
        }
        if (outside && voice.load) {
            auto job = voice.load;
            std::lock_guard<std::mutex> lock(job->mutex);
            if (job->ready) {
                if (job->player) {
                    voice.player = std::move(job->player);
                    voice.player->setPlaybackGain(voice.gain);
                    std::string error;
                    if (!voice.player->play(error)) gSoundStatus = "Ambience: " + error;
                } else gSoundStatus = "Ambience: " + job->error;
                voice.load.reset();
            }
        }
        voice.player->setPlaybackGain(voice.gain);
        voice.player->setPlaybackPaused(!outside && voice.gain == 0.0f);
        const auto error = voice.player->radioPlaybackError();
        if (!error.empty()) gSoundStatus = "Ambience: " + error;
    }
    const bool rainAudible=gRuntime.sounds&&
        gMissionEnvironment.audioSubsystemEnabled&&!gMissionEnvironment.vcsAudioServiceSuppressed&&
        !gMissionEnvironment.cutscene.playing&&outside;
    const float rainGain=VcsRainAmbienceGain(gMissionEnvironment.weatherState.rain,
        rainAudible,gExteriorMix<0.5f)*gSfxVolume;
    if(rainGain>0&&!gRainAmbience)
        if(const auto* sample=gNativeAudio.vcsSharedSample(0,239,gDtzArchive.isPsp()))
            gRainAmbience=gGameAudio.submit(sample->bankPath,sample->slot,true,rainGain,false,true);
    if(gRainAmbience) {
        gRainAmbience->gain=rainGain;
        gRainAmbience->paused=gRuntime.paused||gRuntime.pauseMenu||
            gDebugMenuOpen||rainGain<=0;
        gRainAmbience->requested=rainGain>0;
    }
}

static void updateVcsPlayTestEngines(float seconds) {
    if (!gActive || !gRuntime.sounds || gRuntime.health<=0) {
        for (auto& voice : gEngines) {
            for (auto& player : voice.players) {if(player)player->cancelled=true;player.reset();}
            voice.vehicle = -1;
            voice.scriptHandle = -1;
            voice.bobo={};
        }
        return;
    }
    const bool paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen||
        gMissionEnvironment.cutscene.playing;
    for(auto& voice:gEngines)for(auto& player:voice.players)if(player)player->paused=paused;
    if(paused)return;
    std::vector<std::pair<float, int>> candidates;
    const int remoteVehicle=VcsRemoteVehicleSlot(gRuntime);
    for (size_t index = 0; index < gNativeVehicles.size() && index < gRuntime.vehicles.size(); ++index) {
        const auto& vehicle = gRuntime.vehicles[index];
        if (vehicle.model < gRuntime.modelDefinitions.size() &&
            gRuntime.modelDefinitions[vehicle.model].bicycle()) continue;
        const bool flatTyre=VehicleHasRollingFlatTyre(vehicle)&&std::fabs(vehicle.speed)>.001f;
        const bool fireLoop=vehicle.riderPaint.transforming();
        if (!fireLoop&&!flatTyre&&(vehicle.health <= 0 || (!vehicle.engineOn && !vehicle.siren))) continue;
        if (!fireLoop&&!flatTyre) {
            if (!vehicle.hasDriver && !vehicle.missionDriver && !vehicle.siren &&
                int(index) != gRuntime.occupiedVehicle && int(index)!=remoteVehicle) continue;
        } else if (!fireLoop&&!flatTyre&&!vehicle.siren&&(!vehicle.engineOn || (!vehicle.hasDriver && !vehicle.missionDriver &&
            vehicle.autoPilotMission != 14 && int(index) != gRuntime.occupiedVehicle))) continue;
        const auto& point = gNativeVehicles[index].position;
        const float distance = GameAudioDistance(point);
        const bool retained=std::any_of(gEngines.begin(),gEngines.end(),
            [&](const auto& voice){return voice.vehicle==int(index)&&voice.model==vehicle.model;});
        // # Keep a playing voice across small distance changes and the audible boundary. A noticeably closer car can still take its place.
        const float range=vehicle.siren?(75.0f):
            std::max({60.0f,RetailSkidRange,RetailEngineRange});
        if (int(index)==gRuntime.occupiedVehicle||distance<range+(retained?5.0f:0.0f))
            candidates.emplace_back(int(index)==gRuntime.occupiedVehicle?-1000.0f:
                distance-(retained?8.0f:0.0f),int(index));
    }
    std::sort(candidates.begin(), candidates.end());
    if (candidates.size() > gEngines.size()) candidates.resize(gEngines.size());
    for (auto& voice : gEngines) {
        const auto found = std::find_if(candidates.begin(), candidates.end(), [&](const auto& item) { return item.second == voice.vehicle; });
        if (found == candidates.end()) {
            for (auto& player : voice.players) {if(player)player->cancelled=true;player.reset();}
            voice.vehicle = -1;
            voice.scriptHandle = -1;
            voice.bobo={};
        }
    }
    for (const auto& candidate : candidates) {
        auto found = std::find_if(gEngines.begin(), gEngines.end(), [&](const auto& voice) { return voice.vehicle == candidate.second; });
        if (found == gEngines.end()) {
            found = std::find_if(gEngines.begin(), gEngines.end(), [](const auto& voice) { return voice.vehicle < 0; });
        }
        if (found == gEngines.end()) continue;
        auto& voice = *found;
        const auto& vehicle = gRuntime.vehicles[size_t(candidate.second)];
        if ((voice.model != vehicle.model || voice.playerVehicle!=(candidate.second==gRuntime.occupiedVehicle) ||
            voice.scriptHandle!=vehicle.scriptHandle) && voice.vehicle >= 0) {
            for (auto& player : voice.players) {if(player)player->cancelled=true;player.reset();}
            voice.vehicle = -1;
        }
        if (voice.vehicle < 0) {
            voice.vehicle = candidate.second;
            voice.scriptHandle = vehicle.scriptHandle;
            voice.model = vehicle.model;
            voice.playerVehicle=candidate.second==gRuntime.occupiedVehicle;
            voice.accelerationGear=UINT32_MAX;
            voice.gain=voice.rev=0;
            voice.retryAt=0;
            voice.bobo={};
        }
        const auto* nativeAudio=vehicle.model<gRuntime.modelDefinitions.size()?
            &gRuntime.modelDefinitions[vehicle.model]:nullptr;
        const bool vcsAudio=nativeAudio&&nativeAudio->hasNativeAudio;
        const bool engineAudible=vehicle.engineOn&&vehicle.health>0;
        const bool bobo=vcsAudio&&nativeAudio->modelId==208&&!voice.playerVehicle;
        // # A full decode queue or a temporary device failure must not leave a retained vehicle permanently silent. Keep healthy voices playing.
        if(engineAudible&&!bobo&&gRuntime.elapsed>=voice.retryAt&&
            (!voice.players[0]||voice.players[0]->finished||
             !voice.players[1]||voice.players[1]->finished)) {
            voice.retryAt=gRuntime.elapsed+1.0f;
            const bool motorcycle = vehicle.model < gRuntime.modelDefinitions.size() &&
                gRuntime.modelDefinitions[vehicle.model].motorcycle();
            const bool hasDefinition=vehicle.model<gRuntime.modelDefinitions.size();
            const auto pair=hasDefinition?
                gNativeAudio.enginePair(gRuntime.modelDefinitions[vehicle.model],
                    gNativeVehicles[size_t(candidate.second)].water,voice.playerVehicle,gDtzArchive.isPsp()):
                gNativeAudio.enginePair(gNativeVehicles[size_t(candidate.second)].water,motorcycle,
                    gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?int(gDtzArchive.isPsp()):-1);
            for (size_t layer = 0; layer < 2; ++layer) {
                const auto* sample = pair[layer];
                if (!sample) continue;
                if(voice.players[layer]&&!voice.players[layer]->finished)continue;
                if(voice.players[layer]&&voice.players[layer]->failed)
                    gSoundStatus="Vehicle audio "+sample->label+": "+voice.players[layer]->diagnostic;
                voice.players[layer]=gGameAudio.submit(sample->bankPath,sample->slot,true,0,true,true);
            }
        }
        const float targetRev=vehicle.nativeHandling?std::clamp(vehicle.transmission.rpm+
            std::fabs(vehicle.throttle)*0.12f,0.0f,1.0f):
            std::clamp(std::fabs(vehicle.speed)/std::max(1.0f,vehicle.handlingTopSpeed)+
                std::fabs(vehicle.throttle)*0.35f,0.0f,1.0f);
        const auto& position=gNativeVehicles[size_t(candidate.second)].position;
        const float distance=candidate.second==gRuntime.occupiedVehicle?0.0f:
            GameAudioDistance(position);
        const float targetGain=engineAudible?
            .32f*RetailSoundVolume(127,RetailEngineRange,distance)/127.0f:0;
        const float effectGain=.32f*std::clamp(1-distance/75.0f,0.0f,1.0f);
        const float step=std::isfinite(seconds)?std::clamp(seconds,0.0f,.1f):0.0f;
        voice.rev+=(targetRev-voice.rev)*(1-std::exp(-step*12));
        voice.gain+=(targetGain-voice.gain)*(1-std::exp(-step*10));
        const float rev=voice.rev,gain=voice.gain;
        const bool idleAvailable=voice.players[0]&&!voice.players[0]->failed;
        const bool revAvailable=voice.players[1]&&!voice.players[1]->failed;
        if(bobo) {
            if(voice.players[0])voice.players[0]->cancelled=true;
            voice.players[0].reset();
            const bool wheelsOnGround=vehicle.contactsValid?
                std::any_of(vehicle.wheelContacts.begin(),vehicle.wheelContacts.end(),[](bool value){return value;}):
                vehicle.grounded;
            const auto sound=VcsBoboMotorSound(voice.bobo,vehicle.speed/50.0f,
                nativeAudio->maximumTransmissionVelocity,vehicle.throttle,wheelsOnGround,
                uint32_t(candidate.second),distance);
            auto& motor=voice.players[1];
            if(!sound.volume) {
                if(motor)motor->cancelled=true;
                motor.reset();
            } else if(const auto* sample=gNativeAudio.vcsSharedSample(0,74,gDtzArchive.isPsp())) {
                if(motor&&(motor->finished||motor->failed))motor.reset();
                if(!motor)motor=gGameAudio.submit(sample->bankPath,sample->slot,true,0,true,true);
                if(motor) {
                    motor->gain=float(sound.volume)/127.0f*gSfxVolume;
                    if(sample->frequency)motor->pitch=float(sound.frequency)/float(sample->frequency);
                }
            }
        } else {
            if(idleAvailable) {
                voice.players[0]->gain=gain*(revAvailable?std::sqrt(1-rev):1.0f);
                voice.players[0]->pitch=.9f+rev*.3f;
            }
            if(revAvailable) {
                voice.players[1]->gain=gain*(idleAvailable?std::sqrt(rev):1.0f);
                voice.players[1]->pitch=.75f+rev*.8f;
            }
        }
        auto& siren=voice.players[5];
        if(!vehicle.siren||!nativeAudio) {
            if(siren)siren->cancelled=true;
            siren.reset();
        } else {
            if(!siren||siren->finished) {
                if(const auto* sample=gNativeAudio.vehicleSirenSample(*nativeAudio,gDtzArchive.isPsp())) {
                    siren=gGameAudio.submit(sample->bankPath,sample->slot,true,0,true,true);
                    const auto frequency=nativeAudio->sirenFrequency;
                    if(siren&&sample->frequency&&frequency)siren->pitch=float(frequency)/float(sample->frequency);
                }
            }
            if(siren)siren->gain=vcsAudio?std::min(1.0f,effectGain*2.0f):
                RetailSoundVolume(80,110.0f,distance)/127.0f;
        }
        const bool playerVehicle=candidate.second==gRuntime.occupiedVehicle;
        auto& acceleration=voice.players[4];
        const bool accelerating=vcsAudio&&playerVehicle&&nativeAudio->audioBank>=4&&
            nativeAudio->audioBank<=27&&VcsBankSampleCount(nativeAudio->audioBank)>0&&!gNativeVehicles[size_t(candidate.second)].water&&
            vehicle.throttle>0.15f&&vehicle.speed>0.4f&&!vehicle.handbrake&&vehicle.grounded;
        if(!accelerating) {
            if(acceleration)acceleration->cancelled=true;
            acceleration.reset();voice.accelerationGear=UINT32_MAX;
        } else if(voice.accelerationGear!=vehicle.transmission.gear) {
            if(acceleration)acceleration->cancelled=true;
            acceleration.reset();voice.accelerationGear=vehicle.transmission.gear;
            // # 0x1BA0F4 selects the first sample of the model's dedicated bank.
            if(const auto* sample=gNativeAudio.vcsSample(nativeAudio->audioBank,0,gDtzArchive.isPsp()))
                acceleration=gGameAudio.submit(sample->bankPath,sample->slot,true,0,true,false);
        }
        if(acceleration&&!acceleration->failed&&!acceleration->finished) {
            acceleration->gain=gain;acceleration->pitch=0.9f+rev*0.3f;
            if(acceleration->started&&revAvailable)voice.players[1]->gain=0;
        }
        const bool horn=playerVehicle&&gRuntime.playerControl&&gHornHeld;
        const bool water=gNativeVehicles[size_t(candidate.second)].water;
        const float slip=water||!vehicle.skidRoadContact?0.0f:vehicle.tyreSlip;
        for(size_t layer=2;layer<4;++layer) {
            const float level=layer==2?(horn?std::min(1.0f,effectGain*2.0f):0.0f):
                RetailSkidVolume(slip,distance)/127.0f;
            auto& ticket=voice.players[layer];
            if(level<=0) {
                if(ticket)ticket->cancelled=true;
                ticket.reset();continue;
            }
            if(ticket&&(ticket->failed||ticket->finished))ticket.reset();
            const auto* sample=vcsAudio?(layer==2?
                gNativeAudio.vcsVehicleSample(nativeAudio->hornSample,gDtzArchive.isPsp()):
                gNativeAudio.vcsSharedSample(0,260,gDtzArchive.isPsp())):
                gNativeAudio.vehicleNoise(layer==2,int(gDtzArchive.isPsp()));
            if(!ticket) {
                if(sample) {
                    ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,0,true,true);
                    if(ticket&&layer==2&&sample->frequency) {
                        if(vcsAudio)ticket->pitch=float(nativeAudio->hornFrequency)/float(sample->frequency);
                    }
                }
                else if(!vcsAudio) {
                    const auto named=gNamedSounds.find(layer==2?"car_horn":"tyre_skid");
                    if(named!=gNamedSounds.end())
                        ticket=gGameAudio.submit(named->second,0,false,0,true,true);
                }
            }
            if(ticket) {
                ticket->gain=level;
                if(layer==3&&sample&&sample->frequency)ticket->pitch=RetailSkidFrequency(slip)/sample->frequency;
            }
        }
        const auto flat=VehicleFlatTyreLoop(gNativeAudio,vehicle,gDtzArchive.isPsp());
        const bool flatAdmitted=gMissionEnvironment.audioSubsystemEnabled&&
            (!gMissionEnvironment.vcsAudioServiceSuppressed);
        auto& fire=voice.players[7];
        const float fireGain=flatAdmitted?vehicle.riderPaint.fireGain(voice.playerVehicle?0:distance)*gSfxVolume:0;
        if(fireGain<=0) {
            if(fire)fire->cancelled=true;
            fire.reset();
        } else {
            if(fire&&(fire->failed||fire->finished))fire.reset();
            if(!fire) {
                // # SFX_CAR_ON_FIRE is slot 68 on PS2 and 80 on PSP.
                if(const auto* sample=gNativeAudio.vcsSharedSample(0,68,gDtzArchive.isPsp()))
                    fire=gGameAudio.submit(sample->bankPath,sample->slot,true,fireGain,true,true);
            }
            if(fire) {fire->gain=fireGain;fire->paused=paused;}
        }
        const float flatGain=flatAdmitted?VehicleTyreSoundGain(flat,distance):0;
        auto& flatTicket=voice.players[6];
        if(!flat.sample||flatGain<=0) {
            if(flatTicket)flatTicket->cancelled=true;
            flatTicket.reset();
        } else {
            if(flatTicket&&(flatTicket->failed||flatTicket->finished))flatTicket.reset();
            if(!flatTicket)flatTicket=gGameAudio.submit(flat.sample->bankPath,
                flat.sample->slot,true,0,true,true);
            if(flatTicket) {
                flatTicket->gain=flatGain*gSfxVolume;
                flatTicket->pitch=flat.pitch;flatTicket->paused=paused;
            }
        }
    }
}

