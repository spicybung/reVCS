// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void cancelVcsGameSounds() {
    for(auto& voice:gWeaponLoops) {
        if(voice.ticket)voice.ticket->cancelled=true;
        voice={};
    }
    if(gRainAmbience)gRainAmbience->cancelled=true;
    gRainAmbience.reset();
    for(auto& entry:gPoliceHeliVoices)if(entry.second.ticket)entry.second.ticket->cancelled=true;
    gPoliceHeliVoices.clear();
    for(auto& ticket:gWaterCannonTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
    stopVcsMissionPassedTune(true);gMissionTuneSerial=UINT32_MAX;
    for(auto& voice:gContinuousVoices)if(voice.second.ticket)voice.second.ticket->cancelled=true;
    gContinuousVoices.clear();
    gResprayMotors.stop();
    for(auto& voice:gEngines) {
        for(auto& player:voice.players) {if(player)player->cancelled=true;player.reset();}
        voice.vehicle=-1;
    }
    for(auto& ticket:gSpeechTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
    gSpeechStates.clear();gSpeechTickets.clear();gSpeechIdentities.clear();
    for(auto& entry:gMissionSpeechTickets)if(entry.second)entry.second->cancelled=true;
    gMissionSpeechTickets.clear();gMissionSpeechStates.clear();
    gMissionSpeechIdentities.clear();
    gCharacterSpeechGlobal={};gCharacterSpeechCamera={};
    for(auto& ticket:gSoundTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
    for(auto& ticket:gMissionTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
    if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
    gNativeCutsceneAudio.reset();
    gNativeCutsceneAudioLoad=gNativeCutsceneAudioClear=gNativeCutsceneAudioStart=0;
    gCutsceneMillisecondRemainder=0.0;
    gCutsceneAudioClock={};
    gMissionAudioSerials={};
}
static void discardVcsCutsceneRequests() {
    auto& scene=gMissionEnvironment.cutscene;
    gNativeCutscene.discard(gMissionEnvironment);
    gNativeCutsceneAudioLoad=scene.loadRequest;
    gNativeCutsceneAudioStart=scene.startRequest;
    gNativeCutsceneAudioClear=scene.clearRequest;
    gScmCutsceneLoadSeen=scene.loadRequest;
    gScmCutsceneStartSeen=scene.startRequest;
    gScmCutsceneClearSeen=scene.clearRequest;
}
static bool restartVcsIntroMission() {
    auto& world=gMissionEnvironment;
    const int32_t slot=FindIntroMissionSlot(gGameScm,gMissionVm.vcs);
    if(!gMissionProgram.active() || slot<0 || slot!=world.introMissionSlot ||
        (!gGameMode && gMissionProgram.activeMission()!=slot)) {
        gStatus="The intro mission is unavailable and cannot be restarted.";
        return false;
    }
    std::string error;
    if(!PrepareIntroMissionRestart(gRuntime,world,
        {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gMissionVm.vcs,error)) {
        gStatus=error;
        return false;
    }
    gPlayerWorldX=world.x;
    gPlayerWorldY=world.y;
    gPlayerWorldZ=world.z;
    gPlayerHeading=world.heading+90.0f;
    cancelVcsGameSounds();
    discardVcsCutsceneRequests();
    gPlayerBlend={};
    gPlayerBlend.nativeRunSprintGroup=gTommyMilitaryGroup;
    gPlayerMotion=ePedMotion::Idle;
    if(!gMissionProgram.restartMission(slot,gMissionVm)) {
        gStatus=gMissionProgram.status();
        return false;
    }
    ResetStoriesCamera(gCamera,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading);
    gCameraRefocusRequested=true;
    gStatus="Restarted the intro mission.";
    return true;
}

static void updateVcsPlayerDeath() {
    if(!gActive)return;
    auto& runtime=gRuntime;
    auto& world=gMissionEnvironment;
    auto& state=runtime.playerRestart;
    const auto cause=world.criticalMissionRestartRequested?eRestartCause::Critical:
        runtime.busted?eRestartCause::Arrest:
        runtime.health<=0?eRestartCause::Death:
        world.introMissionRestartQueued?eRestartCause::Critical:eRestartCause::None;
    if(cause!=eRestartCause::None&&state.canBegin()&&
        BeginPlayerRestart(runtime,world,state,cause,false)) {
        world.playerAttachedVehicle=-1;world.playerPositionFrozen=false;
        world.vcsCharacterObjectParents.erase(0);world.vcsCharacterAttachments.erase(0);
        world.playerCollisionEnabled=true;
        world.camera.active=false;world.camera.cutsceneOwned=false;world.camera.restoreRequested=true;
        world.widescreen=false;
        cancelVcsGameSounds();
        discardVcsCutsceneRequests();
        if(!state.introMissionRestart && gMissionProgram.active())
            gMissionProgram.failMission(gMissionVm,
                cause==eRestartCause::Arrest?"Mission failed: Busted.":
                cause==eRestartCause::Critical?"Mission failed: Critical restart.":"Mission failed: Wasted.");
        else if(!state.introMissionRestart)gMissionVm.handleDeathArrest(cause==eRestartCause::Arrest?
            eMissionFailure::Arrest:eMissionFailure::Death);
    }
    if(!state.active())return;
    const auto step=StepPlayerRestart(state,world.gameMilliseconds);
    if(step.resurrectionRequested) {
        if(state.cause==eRestartCause::Death)
            ApplyPlayerRestartPresentation(runtime,world,state);
        if(state.introMissionRestart) {
            gRestartIntro = true;
            return;
        }
        CRestartPoint point;std::string error;
        if(!ApplyPlayerRestart(runtime,world,gNativeVehicles,state,
            {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gMissionVm.vcs,
            true,point,error)) {
            gStatus=error;return;
        }
        gPlayerWorldX=point.position.x;gPlayerWorldY=point.position.y;gPlayerWorldZ=point.position.z;
        gPlayerHeading=point.heading;gPlayerMotion=ePedMotion::Idle;
        gPlayerBlend={};
        gPlayerBlend.nativeRunSprintGroup=gTommyMilitaryGroup;
        ResetStoriesCamera(gCamera,point.position,point.heading);
        gCameraRefocusRequested=true;gRestartIntro=false;
        gStoriesSky.setTime(runtime.clockHour);
        gStatus=point.overridden?"Returned to the mission restart point.":
            state.cause==eRestartCause::Arrest?"Released from police custody.":"Released from hospital.";
    }
    if(step.controlReleased)ReleasePlayerRestartControl(runtime,world);
    ApplyPlayerRestartPresentation(runtime,world,state);
}

static void discoverVcsPlayTestSounds() {
    cancelVcsGameSounds();
    gSpeechBank.clear();
    gSpeechStates.assign(gRuntime.pedestrians.size()+1,{});
    gSpeechTickets.assign(gSpeechStates.size(),{});
    for(size_t i=0;i<gSpeechStates.size();++i)gSpeechStates[i].random^=uint32_t(i+1)*2654435761u;
    gSoundPlayer.close();gSoundPaths={};gSoundClips={};
    for(auto& voice:gSfxVoices) voice.close();
    for (auto& voice : gEngines) {
        for (auto& player : voice.players) {if(player)player->cancelled=true;player.reset();}
        voice.vehicle = -1;
    }
    gNativeAudio.clear();
    gSoundBanks.clear();gBankSampleCounts.clear();gBankStrides.clear();
    gNamedSounds.clear();gUnresolvedAudio=0;
    gSoundBankSelection=0;gSoundSampleSelection=0;
    const std::array<std::vector<std::wstring>,PlayTestSoundCount> aliases={{
        {L"footstep",L"footstep_concrete"},{L"jump"},{L"land",L"landing"},
        {L"vehicle_enter",L"car_door_open"},{L"vehicle_exit",L"car_door_close"},
        {L"damage",L"pain"},{L"water_splash"},{},{},{L"weapon_pickup"},{L"punch",L"melee"},{L"explosion"},
        {},{},{},{},{},{},{L"melee_swing",L"swing",L"swish",L"weapon_swipe"}
    }};
    for(const auto& asset:gRetailAssets.files) {
        if(asset.group!="Audio") continue;
        const auto source=std::filesystem::path(asset.path);
        auto extension=source.extension().wstring(),stem=source.stem().wstring();
        const auto lower=[](std::wstring& value) {
            std::transform(value.begin(),value.end(),value.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
        };
        lower(extension);lower(stem);
        if(extension==L".wav"||extension==L".vag") {
            gNamedSounds.emplace(narrow(stem),asset.path);
            for(size_t event=0;event<aliases.size();++event)
                if(gSoundPaths[event].empty()&&std::find(aliases[event].begin(),aliases[event].end(),stem)!=aliases[event].end())
                    gSoundPaths[event]=asset.path;
        }
        if(extension==L".raw") {
            std::string diagnostic;
            const size_t count=gNativeAudio.addPspBank(asset.path,diagnostic,
                gDtzArchive.gameVariant()==eDtzGameVariant::Vcs);
            if(count) {
                gSoundBanks.push_back(asset.path);
                gBankSampleCounts.push_back(count);
                gBankStrides.push_back(48);
                if(count==5526&&gNativeAudio.verifiesVcsSpeechBank(asset.path))
                    gSpeechBank=asset.path;
            }
            continue;
        }
        if(extension!=L".sdt") continue;
        auto raw=source;raw.replace_extension(L".RAW");
        if(!std::filesystem::is_regular_file(raw)) raw.replace_extension(L".raw");
        std::error_code error;const auto rawSize=std::filesystem::file_size(raw,error);
        if(error||asset.bytes>4*1024*1024) continue;
        std::ifstream input(source,std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
        CSdtIndex index;std::string diagnostic;
        if(!DecodeSdtIndex(bytes,rawSize,index,diagnostic)) continue;
        gSoundBanks.push_back(asset.path);
        gNativeAudio.addBank(asset.path,index,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs);
        if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&index.samples.size()==5526&&
            gNativeAudio.verifiesVcsSpeechBank(asset.path))gSpeechBank=asset.path;
        gBankSampleCounts.push_back(index.samples.size());gBankStrides.push_back(index.stride);
    }
    gSoundStatus=std::to_string(gSoundBanks.size())+" SDT/RAW banks, "+
        std::to_string(gNativeAudio.samples.size())+" VAG sounds found.";
}
static std::vector<CEffect> buildVcsWorldParticleEmitters() {
    std::vector<CEffect> result;
    const auto& definitions=gDtzArchive.leeds2dfxEffects();
    for(const auto& instance:gDtzArchive.leeds2dfxWorldInstances()) {
        if(!instance.valid||instance.effectIndex>=definitions.size())continue;
        const auto& source=definitions[instance.effectIndex];
        if(!source.valid||source.effectType!=1)continue;
        eParticleKind kind;
        if(!WorldParticleKind(source.particleSubtype,kind))continue;
        CEffect effect;effect.position={instance.worldX,instance.worldY,instance.worldZ};
        effect.direction={instance.rightX*source.directionX+instance.upX*source.directionY+instance.atX*source.directionZ,
            instance.rightY*source.directionX+instance.upY*source.directionY+instance.atY*source.directionZ,
            instance.rightZ*source.directionX+instance.upZ*source.directionY+instance.atZ*source.directionZ};
        effect.direction.x=std::clamp(effect.direction.x,-8.0f,8.0f);
        effect.direction.y=std::clamp(effect.direction.y,-8.0f,8.0f);
        effect.direction.z=std::clamp(effect.direction.z,-8.0f,8.0f);
        if(kind==eParticleKind::Water && std::hypot(effect.direction.x,effect.direction.y,effect.direction.z)<0.01f)
            effect.direction.z=2.5f;
        effect.kind=kind;effect.permanent=true;
        effect.radius=std::clamp(std::fabs(source.particleScale)*0.2f,0.05f,1.5f);
        result.push_back(effect);
    }
    return result;
}


static void closeVcsPlayTestRadio() {
    gRadioBroadcast.cancelRetune();
    uint32_t position=0;
    const bool positionKnown=(gBroadcastChannel>=0||gRadioBulletinStream>=0)&&
        gRadioPlayer->playbackPositionMilliseconds(position);
    auto& bulletin=gMissionEnvironment.radioBulletin;
    if(gRadioBulletinStream>=0) {
        if(bulletin.active&&bulletin.stream==gRadioBulletinStream)
            bulletin.interrupt(positionKnown?position:bulletin.resumeMilliseconds);
        gRadioBulletinStream=-1;
    } else if(gBroadcastChannel>=0&&positionKnown) {
        gRadioBroadcast.remember(gBroadcastChannel,position,gMissionEnvironment.gameMilliseconds);
    }
    gBroadcastChannel=-1;
    cancelVcsRadioLoad();
    gRadioPlayer->close();
    gRadioStarted=false;
}

// # Radio - Stations & tracks
static void discoverVcsPlayTestRadio() {
    if(gRainAmbience)gRainAmbience->cancelled=true;
    gRainAmbience.reset();
    gScriptMusicVoice=CAmbientVoice{};
    gScriptMusicStream=-1;
    closeVcsPlayTestRadio();
    gRadioBroadcast={};
    gRadioTracks.clear();
    gRadioStations.clear();
    gPoliceRadioPath.clear();
    for (auto& voice : gAmbience) {
        voice.load.reset();
        voice.player->close();
        voice.path.clear();
        voice.gain = 0;
        voice.attempted = false;
    }
    gAmbientProbe = 0;
    gWaterMix = 0;
    gRadioStation=0;
    gScriptRadio=false;gScriptRadioClear=0;
    gRadioRemaining=0;
    gRadioWasDriving=false;gRadioVehicle=-1;gRadioHeld=false;
    gRadioOccupiedVehicle=-1;
    for (const auto& asset:gRetailAssets.files) {
        if(asset.group!="Audio" || asset.bytes==0)continue;
        const auto path=std::filesystem::path(asset.path);
        auto lower=[](std::wstring value) {
            std::transform(value.begin(),value.end(),value.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
            return value;
        };
        const std::wstring name=lower(path.stem().wstring());
        const std::wstring extension=lower(path.extension().wstring());
        if(extension!=L".vb"&&extension!=L".mp3"&&extension!=L".ogg"&&extension!=L".at3"&&extension!=L".aa3"&&extension!=L".oma"&&extension!=L".wav")continue;
        if (PoliceRadioStream(path.stem().u8string())) {
            if (gPoliceRadioPath.empty() ||
                RadioSourcePriority(path,gDtzArchive.isPsp()) >
                RadioSourcePriority(gPoliceRadioPath,gDtzArchive.isPsp()))
                gPoliceRadioPath = asset.path;
            continue;
        }
        if(name==L"city"||name==L"water") {
            auto& ambience=gAmbience[name==L"city"?0:1];
            if(ambience.path.empty()||RadioSourcePriority(path,gDtzArchive.isPsp())>
                RadioSourcePriority(ambience.path,gDtzArchive.isPsp()))ambience.path=asset.path;
        }
        // MUSIC also contains cutscenes, mission stings and end credits.
        const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
        auto station=RadioStationInfo(path.stem().u8string(),vcs);
        if(station.key.empty()||RadioStationOrder(station.key,vcs)>=(9))continue;
        const auto duplicate=std::find_if(gRadioStations.begin(),gRadioStations.end(),
            [&](const auto& existing){return existing.key==station.key;});
        if(duplicate!=gRadioStations.end()) {
            const size_t index=size_t(duplicate-gRadioStations.begin());
            // # Prefer the native stream when an extracted copy is also present.
            if(RadioSourcePriority(path,gDtzArchive.isPsp()) >
                RadioSourcePriority(gRadioTracks[index],gDtzArchive.isPsp()))
                gRadioTracks[index]=asset.path;
            continue;
        }
        gRadioStations.push_back(std::move(station));
        gRadioTracks.push_back(asset.path);
    }
    std::vector<size_t> stationOrder;
    for(size_t index=0;index<gRadioStations.size();++index)stationOrder.push_back(index);
    std::sort(stationOrder.begin(),stationOrder.end(),[](size_t first,size_t second) {
        const bool vcs = gDtzArchive.gameVariant() == eDtzGameVariant::Vcs;
        const int firstOrder = RadioStationOrder(gRadioStations[first].key, vcs);
        const int secondOrder = RadioStationOrder(gRadioStations[second].key, vcs);
        return firstOrder == secondOrder ? gRadioStations[first].key < gRadioStations[second].key :
            firstOrder < secondOrder;
    });
    auto tracks=std::move(gRadioTracks);
    auto stations=std::move(gRadioStations);
    gRadioTracks.clear();gRadioStations.clear();
    for(size_t index:stationOrder) {
        gRadioTracks.push_back(std::move(tracks[index]));
        gRadioStations.push_back(std::move(stations[index]));
    }
    refreshVcsUserTracks();
    gRadioStations.push_back({"usertracks", "User Tracks"});
    gRadioTracks.push_back({});
    gRuntime.radioStationStem.clear();
    gRuntime.radioStationLabel="Radio Off";
    gRuntime.radioPopupTime=0;
    gRadioStatus=gRadioTracks.empty()?"No radio tracks were found in AUDIO/MUSIC.":
        std::to_string(gRadioTracks.size())+" radio tracks found.";
}
static void loadVcsPlayTestRadio(const std::wstring& path,double startSeconds,bool looping,
    bool retryFromBeginning) {
    auto job=std::make_shared<CRadioLoad>();
    gRadioLoad=job;
    std::thread([job,path,startSeconds,looping,retryFromBeginning]() {
        const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        std::string error;
        std::unique_ptr<CMediaFile> player;
        bool loaded=false;
        try {
            player=CMediaFile::gameAudioPlayer();
            loaded=player->loadRadioStream(path,error,startSeconds,job->cancelled)&&!player->clips().empty();
            if(!loaded&&!job->cancelled->load(std::memory_order_acquire)&&retryFromBeginning&&startSeconds>0) {
                player=CMediaFile::gameAudioPlayer();
                loaded=player->loadRadioStream(path,error,0,job->cancelled)&&!player->clips().empty();
                job->restartedFromBeginning=loaded;
            }
            if (loaded) player->setPlaybackLooping(looping);
        } catch(const std::exception& exception) {
            error="Could not read radio audio: "+std::string(exception.what());
        } catch(...) {
            error="Radio audio could not be read.";
        }
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            if(loaded)job->player=std::move(player);
            job->error=error;job->name=std::filesystem::path(path).filename().u8string();job->ready=true;
        }
        if(SUCCEEDED(com))CoUninitialize();
    }).detach();
}
static void startVcsPlayTestRadio(double startSeconds=-1, bool restarting=false, int sourceVehicle=-1,
    bool manualTune=false) {
    if(manualTune)gRadioOccupiedVehicle=gRuntime.occupiedVehicle;
    gUserTrackStarted = false;
    closeVcsPlayTestRadio();
    gRadioRestarted=restarting;
    gRadioRemaining=0;
    if(!gActive)return;
    if (sourceVehicle < 0) sourceVehicle = gRuntime.occupiedVehicle;
    const bool hasVehicle = sourceVehicle >= 0 && size_t(sourceVehicle) < gRuntime.vehicles.size();
    const bool exterior = hasVehicle && gRuntime.occupiedVehicle < 0 && !gScriptRadio;
    const bool police = hasVehicle && VehicleUsesPoliceRadio(gRuntime,
        gRuntime.vehicles[size_t(sourceVehicle)]);
    const bool vcs = gDtzArchive.gameVariant() == eDtzGameVariant::Vcs;
    if(police||gScriptRadio)gRuntime.radioCarousel.reset();
    if (police) gScriptRadio = false;
    if (!gScriptRadio && !hasVehicle) return;
    if (hasVehicle && !exterior && !gScriptRadio) {
        gRuntime.vehicles[size_t(sourceVehicle)].radioStation = police ?
            ExteriorPoliceStation : int(gRadioStation);
    }
    gRuntime.radioPopupTime = police || exterior ? 0.0f : 3.0f;
    if(!police&&gRadioStation>=gRadioTracks.size()) {
        gRuntime.radioStationStem.clear();gRuntime.radioStationLabel="Radio Off";
        gRadioStatus="Radio off";return;
    }
    gRuntime.radioStationStem=police?"police":gRadioStations[gRadioStation].key;
    gRuntime.radioStationLabel=police?"Police Radio":gRadioStations[gRadioStation].label;
    const bool userTracks = !police && gRuntime.radioStationStem == "usertracks";
    if (userTracks && gUserTracks.empty()) {
        gRadioStatus = "User Tracks is empty. Add music to Documents/GTA Vice City Stories User Files/User Tracks, then rescan.";
        return;
    }
    const auto path = police ? gPoliceRadioPath : userTracks ?
        gUserTracks[gUserTrack % gUserTracks.size()].wstring() :
        gRadioTracks[gRadioStation];
    const bool pspUserTracks=userTracks&&gDtzArchive.isPsp();
    gBroadcastChannel=police?PoliceRadioChannel(vcs):
        pspUserTracks?111:RadioStationOrder(gRuntime.radioStationStem,vcs);
    if (police && path.empty()) {
        gRadioStatus = "Police radio stream was not found in AUDIO/MUSIC.";
        return;
    }
    if(startSeconds<0&&pspUserTracks&&gMissionEnvironment.radioBulletin.resuming())
        startSeconds=double(gRadioBroadcast.stations[111].milliseconds)/1000.0;
    if(startSeconds<0)
        startSeconds=gRadioBroadcast.position(gBroadcastChannel,vcs,
            gMissionEnvironment.gameMilliseconds,std::filesystem::path(path),gDtzArchive.isPsp());
    if(restarting)
        gRadioBroadcast.remember(gBroadcastChannel,0,gMissionEnvironment.gameMilliseconds);
    gRadioStatus="Loading radio...";
    loadVcsPlayTestRadio(path,startSeconds,!userTracks,gDtzArchive.isPsp()&&!userTracks&&!restarting);
}
static void startVcsRadioBulletin() {
    auto& bulletin=gMissionEnvironment.radioBulletin;
    const std::string stem=VcsMusicStreamStem(bulletin.stream,gDtzArchive.isPsp());
    std::filesystem::path source;
    for(const auto& asset:gRetailAssets.files) {
        if(asset.group!="Audio"||!asset.bytes)continue;
        const auto path=std::filesystem::path(asset.path);
        auto name=path.stem().u8string();
        const auto lower=[](unsigned char c){return char(std::tolower(c));};
        std::transform(name.begin(),name.end(),name.begin(),lower);
        if(name!=stem)continue;
        auto extension=path.extension().u8string();
        std::transform(extension.begin(),extension.end(),extension.begin(),lower);
        if(extension!=".at3"&&extension!=".vb"&&extension!=".aa3"&&extension!=".oma"&&extension!=".wav"&&
            extension!=".mp3"&&extension!=".ogg"&&extension!=".flac")continue;
        if(PreferRadioSource(path,source,gDtzArchive.isPsp()))source=path;
    }
    if(source.empty()) {
        gRadioStatus="Radio news file missing: "+stem;
        gSoundStatus=gRadioStatus;
        bulletin.finish();
        return;
    }
    closeVcsPlayTestRadio();
    bulletin.start();
    gRadioBulletinStream=bulletin.stream;
    gUserTrackStarted=false;
    gRadioStatus="Loading radio news: "+stem;
    loadVcsPlayTestRadio(source.wstring(),bulletin.resumeMilliseconds/1000.0,false,false);
}

static void cycleVcsPlayTestRadio(int direction) {
    if(gMissionEnvironment.radioBulletin.active||gScriptRadio||OccupiedVehicleUsesPoliceRadio(gRuntime)||
        gRadioTracks.empty() || gRuntime.occupiedVehicle<0)return;
    const size_t choices=gRadioTracks.size()+1;
    const int previous=int(gRadioStation);
    gRadioStation=direction<0?(gRadioStation+choices-1)%choices:
        (gRadioStation+1)%choices;
    if(gRuntime.radioCarouselEnabled) {
        std::vector<CRadioCarouselStation> stations;
        stations.reserve(gRadioStations.size()+1);
        for(const auto& station:gRadioStations)
            stations.push_back({station.key,station.label});
        stations.push_back({{},"Radio Off"});
        gRuntime.radioCarousel.setStations(std::move(stations));
        gRuntime.radioCarousel.switchStation(previous,int(gRadioStation),direction);
    }
    gRuntime.soundEvents.emplace_back(eSound::RadioSwitch);
    startVcsPlayTestRadio(-1,false,-1,true);
}
#include "src/core/GameAudio.h"
#include "src/audio/NativeWaterCannonAudio.h"
#include "src/audio/NativePoliceHeliAudio.h"
static void updateVcsPlayTestRadio(float seconds) {
    CAudioMixer::setVcsHallArea(gActive &&
        gMissionEnvironment.audioSubsystemEnabled &&
        gRuntime.visibleArea > 0 ? gRuntime.visibleArea : 0);
    static uint32_t radioSceneStart=0;
    updateVcsMissionPassedTune();
    updateVcsPlayTestAmbience(seconds);
    updateVcsPlayTestScriptMusic();
    updateVcsPlayTestEngines(seconds);
    if(!gActive) {
        closeVcsPlayTestRadio();
        gMissionEnvironment.radioBulletin.finish();
        gRadioOccupiedVehicle=-1;
        gScriptRadio=false;gRadioWasDriving=false;gRadioVehicle=-1;gRadioRemaining=0;
        return;
    }
    auto& script=gMissionEnvironment;
    const bool scriptTuning=script.radioChannelChanged||gScriptRadio||
        gRadioBroadcast.retune.channel>=0;
    const bool ps2Vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&!gDtzArchive.isPsp();
    const int attached=ps2Vcs?VcsRadio::attachedRadioVehicle(gRuntime,script):-1;
    const int listener=attached>=0?attached:gRuntime.occupiedVehicle;
    const bool occupiedPolice = attached>=0 ?
        VehicleUsesPoliceRadio(gRuntime,gRuntime.vehicles[size_t(attached)]) :
        OccupiedVehicleUsesPoliceRadio(gRuntime);
    if (occupiedPolice) {
        script.radioChannelChanged = false;
        if (gScriptRadio) {
            gScriptRadio = false;
            closeVcsPlayTestRadio();
            gRadioWasDriving = false;
            gRadioVehicle = -1;
        }
    }
    const bool customRadio=gRadioStation<gRadioStations.size()&&
        gRadioStations[gRadioStation].key=="usertracks";
    if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&gDtzArchive.isPsp()&&customRadio)
        script.radioChannelChanged=false;
    if(script.radioChannelChanged)gRadioBroadcast.cancelRetune();
    if(const auto resume=gRadioBroadcast.serviceRetune(listener,gRuntime.paused||
        gRuntime.pauseMenu||gDebugMenuOpen||script.vcsAudioServiceSuppressed,script.gameMilliseconds)) {
        startVcsPlayTestRadio(*resume,false,listener);
        gRuntime.radioPopupTime=0;
    }
    if(script.radioChannelChanged&&!script.radioBulletin.active) {
        script.radioChannelChanged=false;
        // # VCS passes the station as an unsigned byte; 255 is ignored by 0x188F18.
        const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
        const unsigned channel=uint8_t(script.radioChannel);
        const char* key=RadioChannelKey(int(channel),vcs);
        if(ps2Vcs&&listener<0) {
            // # 0x188F70 still stores the cursor. The no-vehicle path at 0x18A1E8 selects ambient audio.
            gScriptRadio=false;
            gRadioBroadcast.rememberScript(int(channel),script.radioPosition,script.gameMilliseconds,false);
        } else if(key) {
            const auto station=std::find_if(gRadioStations.begin(),gRadioStations.end(),
                [&](const auto& value){return value.key==key;});
            if(station==gRadioStations.end()) {
                closeVcsPlayTestRadio();gScriptRadio=false;
                gRadioStation=gRadioTracks.size();
                gRadioStatus="Scripted radio stream was not found: "+std::string(key);
            }
            else {
                gScriptRadio=attached<0&&(script.cutscene.playing||script.camera.cutsceneOwned||
                    script.widescreen||gRuntime.occupiedVehicle<0);
                gScriptRadioClear=script.cutscene.clearRequest;
                radioSceneStart=script.cutscene.startRequest;
                gRadioStation=size_t(station-gRadioStations.begin());
                const int playingChannel=gRadioStarted&&!gRadioLoad&&
                    gRadioBulletinStream<0&&
                    gRadioPlayer->isPlaying()?gBroadcastChannel:-1;
                closeVcsPlayTestRadio();
                const bool tuneNow=gRadioBroadcast.tuneScript(int(channel),script.radioPosition,
                    script.gameMilliseconds,gDtzArchive.isPsp(),gRadioTracks[gRadioStation],
                    playingChannel,listener);
                if(attached>=0)gRuntime.vehicles[size_t(attached)].radioStation=int(gRadioStation);
                if(tuneNow)startVcsPlayTestRadio(-1,false,listener);
                if(!gScriptRadio) {
                    gRadioWasDriving=true;
                    gRadioVehicle=listener;
                }
                gRuntime.radioPopupTime=0;
            }
        } else if(channel==unsigned(9)) {
            gScriptRadio=false;closeVcsPlayTestRadio();
            gRadioStation=gRadioTracks.size();
            if(listener>=0&&size_t(listener)<gRuntime.vehicles.size())
                gRuntime.vehicles[size_t(listener)].radioStation=int(gRadioStation);
        } else if(channel!=255) {
            gRadioStatus="Scripted radio channel has no verified station mapping: "+std::to_string(script.radioChannel);
        }
    }
    if(gScriptRadio&&(script.cutscene.clearRequest!=gScriptRadioClear||
        script.cutscene.startRequest!=radioSceneStart)) {
        gScriptRadio=false;closeVcsPlayTestRadio();
        gRadioWasDriving=false;gRadioVehicle=-1;
    }
    const bool cinematic=script.cutscene.playing||script.camera.cutsceneOwned||
        script.widescreen||gCutsceneActive;
    const bool driving=script.inVehicle&&!cinematic&&gRuntime.occupiedVehicle>=0&&
        size_t(gRuntime.occupiedVehicle)<gRuntime.vehicles.size();
    // # A streaming exterior radio can already point to the car being hijacked.
    const int occupied=gRuntime.occupiedVehicle;
    if(occupied<0||driving||cinematic||scriptTuning)gRadioOccupiedVehicle=occupied;
    const auto exterior = attached<0 && !cinematic && !gScriptRadio ?
        ExteriorVehicleRadio(gRuntime, gNativeVehicles, gRuntime.playerPosition,
            gCamera.yaw, int(gRadioStations.size())) : CExteriorRadioSource{};
    const int sourceVehicle = driving||attached>=0 ? listener : exterior.vehicle;
    const bool vehicleRadio = sourceVehicle >= 0;
    const bool policeRadio = driving||attached>=0 ? occupiedPolice : exterior.vehicle >= 0 &&
        VehicleUsesPoliceRadio(gRuntime, gRuntime.vehicles[size_t(exterior.vehicle)]);
    if (exterior.mix.active) {
        gRuntime.radioPopupTime = 0.0f;
        gRuntime.radioCarousel.reset();
    }
    if(!vehicleRadio&&!gScriptRadio) {
        // # Abandon in-flight station loads as well as the audible player.
        closeVcsPlayTestRadio();
        gScriptRadio=false;
        gRadioWasDriving=false;
        gRadioVehicle=-1;
        gRadioRemaining=0;
        gRuntime.radioPopupTime=0;
        gRuntime.radioCarousel.reset();
        return;
    }
    const bool interrupted=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen||
        (attached<0&&!gScriptRadio&&(gMissionEnvironment.cutscene.playing||gCutsceneActive));
    const bool cutsceneSpeech=gNativeCutsceneAudio &&
        gNativeCutsceneAudio->started && !gNativeCutsceneAudio->finished;
    const bool speech=gRuntime.sounds && (cutsceneSpeech ||
        std::any_of(gMissionEnvironment.audioSlots.begin(),
        gMissionEnvironment.audioSlots.end(),[](const auto& slot) {
            return slot.playFlag&&slot.playbackStarted&&!slot.finished;
        }));
    const float volume=((vehicleRadio||gScriptRadio)&&gRuntime.sounds&&gRuntime.radioEnabled&&
        script.radioEnabled&&script.frontendAudioEnabled)&&!interrupted&&
        !gMissionPassedTune?(speech?20.0f/127.0f:1.0f)*gMusicVolume*GameMusicFadeGain():0.0f;
    gRadioPlayer->setExteriorRadioMix(exterior.mix);
    gRadioPlayer->setPlaybackGain(volume);
    gRadioPlayer->setPlaybackPaused(interrupted);
    const bool wasPoliceRadio = gBroadcastChannel ==
        PoliceRadioChannel(gDtzArchive.gameVariant() == eDtzGameVariant::Vcs);
    if (vehicleRadio && policeRadio && (!gRadioWasDriving ||
        gRadioVehicle != sourceVehicle || !wasPoliceRadio)) {
        gRadioVehicle = sourceVehicle;
        startVcsPlayTestRadio(-1, false, sourceVehicle);
    }
    if(!policeRadio&&!gScriptRadio&&vehicleRadio && (!gRadioWasDriving ||
        gRadioVehicle!=sourceVehicle || wasPoliceRadio)) {
        const int index=sourceVehicle;
        if(size_t(index)<gRuntime.vehicles.size() && !gRadioTracks.empty()) {
            auto& station=gRuntime.vehicles[size_t(index)].radioStation;
            if(station<0) {
                const auto& definition=gRuntime.vehicles[size_t(index)].nativeDefinition;
                if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs) {
                    const int initial=gRuntime.vehicles[size_t(index)].initialRadioChannel;
                    const int channel=initial>=0?initial:VcsRadio::vehicleStation(int32_t(definition.modelId),
                        definition.nativeRadioStation,[&] {return script.nextNativeRandom();});
                    if(channel==111||(gDtzArchive.isPsp()&&customRadio))
                        station=int(gRadioStation);
                    else {
                        const char* key=RadioChannelKey(channel,true);
                        const auto selected=std::find_if(gRadioStations.begin(),gRadioStations.end(),
                            [&](const auto& available){return key&&available.key==key;});
                        station=int(selected-gRadioStations.begin());
                    }
                } else station=index%int(gRadioTracks.size());
            }
            const size_t selection=size_t(station)%(gRadioTracks.size()+1);
            const bool change=selection!=gRadioStation || wasPoliceRadio;
            gRadioVehicle=index;gRadioStation=selection;
            gRuntime.radioPopupTime=driving?3.0f:0.0f;
            if(change || (!gRadioLoad && !gRadioPlayer->isPlaying() &&
                selection<gRadioTracks.size())) {
                startVcsPlayTestRadio(-1,false,sourceVehicle);
            }
        }
    }
    gRadioWasDriving=vehicleRadio;
    auto& bulletin=script.radioBulletin;
    const bool pspUserTracks=gDtzArchive.isPsp()&&gRuntime.radioStationStem=="usertracks"&&
        !gUserTracks.empty();
    if(bulletin.pending()||gRadioBulletinStream>=0) {
        const bool tunedStation=gRadioStation<gRadioStations.size()&&
            (RadioStationOrder(gRadioStations[gRadioStation].key,true)<9||pspUserTracks);
        const bool radioEligible=vehicleRadio&&!policeRadio&&!gScriptRadio&&tunedStation&&
            gRuntime.health>0&&!gRuntime.busted&&gRuntime.radioEnabled&&
            script.radioEnabled&&script.frontendAudioEnabled&&!gMissionPassedTune&&
            VcsRadio::vehicleHasRadio(int32_t(gRuntime.vehicles[size_t(sourceVehicle)].nativeDefinition.modelId));
        if(gRadioBulletinStream>=0&&
            (!radioEligible||!bulletin.active||bulletin.stream!=gRadioBulletinStream)) {
            startVcsPlayTestRadio(-1, false, sourceVehicle);
        } else if(bulletin.pending()&&driving&&radioEligible&&!interrupted&&!gRadioLoad) {
            startVcsRadioBulletin();
        }
    }
    if(gRadioLoad) {
        auto job=gRadioLoad;
        std::lock_guard<std::mutex> lock(job->mutex);
        if(job->ready) {
            if(job->player) {
                gRadioPlayer=std::move(job->player);
                gRadioPlayer->setExteriorRadioMix(exterior.mix);
                gRadioPlayer->setPlaybackGain(volume);
                gRadioPlayer->setPlaybackPaused(interrupted);
                std::string error;
                gRadioPlayer->setZeroToHero(script.passedMissions.count(ZeroToHeroMissionKey)!=0);
                if(gRadioPlayer->play(error)) {
                    gRadioStarted=true;
                    if(job->restartedFromBeginning) {
                        gRadioRestarted=true;
                        gRadioBroadcast.remember(gBroadcastChannel,0,script.gameMilliseconds);
                    }
                    gRadioRemaining=float(gRadioPlayer->clips()[0].durationSeconds);
                    gUserTrackStarted = gRadioBulletinStream<0&&gRuntime.radioStationStem=="usertracks";
                    gRadioStatus=(gRadioBulletinStream>=0?"Radio news: ":"Radio: ")+job->name;
                } else gRadioStatus="Radio: "+error;
            } else gRadioStatus="Radio: "+job->error;
            gRadioLoad.reset();
        }
    }
    const auto error=gRadioPlayer->radioPlaybackError();
    if(!error.empty())gRadioStatus="Radio: "+error;
    if(gRadioBulletinStream>=0&&!gRadioLoad&&!gRadioPlayer->isPlaying()) {
        const auto decoderError=gRadioPlayer->radioPlaybackError();
        if(!decoderError.empty())gSoundStatus="Radio news: "+decoderError;
        else if(!gRadioStarted)gSoundStatus="Radio news: "+gRadioStatus;
        bulletin.finish();
        const double resumeStation=pspUserTracks?double(gRadioBroadcast.stations[111].milliseconds)/1000.0:-1.0;
        startVcsPlayTestRadio(resumeStation, false, sourceVehicle);
        gRuntime.radioPopupTime=0;
    }
    if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&gRadioStarted&&
        (vehicleRadio||gScriptRadio)&&!gUserTrackStarted&&gRadioBulletinStream<0&&
        !script.radioChannelChanged&&
        VcsRadio::restartStoppedStream(gBroadcastChannel,
            !gRadioPlayer->isPlaying(),interrupted,bool(gRadioLoad),gRadioRestarted))
        startVcsPlayTestRadio(0, true, sourceVehicle);
    if (gUserTrackStarted && !gRadioLoad && !gRadioPlayer->isPlaying() &&
        !interrupted && volume > 0 && error.empty() && !gUserTracks.empty()) {
        gUserTrack = (gUserTrack + 1) % gUserTracks.size();
        startVcsPlayTestRadio(-1, false, sourceVehicle);
    }
}
static uint32_t CutsceneElapsedMilliseconds(float seconds, bool waitingForAudio=false) {
    if(waitingForAudio) {
        gCutsceneMillisecondRemainder=0.0;
        return 0;
    }
    if(!std::isfinite(seconds)||seconds<=0.0f)return 0;
    const double milliseconds=double(seconds)*1000.0+
        gCutsceneMillisecondRemainder;
    const auto wholeMilliseconds=uint32_t(std::min(milliseconds,double(UINT32_MAX)));
    gCutsceneMillisecondRemainder=milliseconds>=double(UINT32_MAX)?0:
        milliseconds-double(wholeMilliseconds);
    return wholeMilliseconds;
}

static uint32_t NativeCutsceneElapsedMilliseconds(float seconds) {
    if(!gMissionEnvironment.cutscene.playing)return 0;
    const auto& ticket=gNativeCutsceneAudio;
    if(ticket&&ticket->paused)return CutsceneElapsedMilliseconds(seconds,true);
    const uint32_t wall=CutsceneElapsedMilliseconds(seconds);
    const uint32_t elapsed=gCutsceneAudioClock.advance(wall, bool(ticket), false,
        ticket&&ticket->failed, ticket&&ticket->cancelled, ticket&&ticket->started,
        ticket&&ticket->finished, ticket&&ticket->playbackPositionValid,
        ticket?ticket->playbackMilliseconds.load():0);
    if(ticket&&gCutsceneAudioClock.fallbackActive()) {
        // # Do not play late dialogue after the scene has continued on its own clock.
        ticket->cancelled=true;
        gSoundStatus="Cutscene audio stalled; using the scene timer.";
    }
    return elapsed;
}

static void updateVcsScmCutscene(float seconds) {
    if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs) {
        auto& scene=gMissionEnvironment.cutscene;
        const auto queueAudio=[&]() {
            if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
            gNativeCutsceneAudio.reset();
            std::shared_ptr<CSceneSpeech> dialogue;
            if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs) {
                auto cues=FindCutsceneSpeakers(gNativeCutscene.scene());
                if(!cues.empty())dialogue=std::make_shared<CSceneSpeech>(std::move(cues));
            }
            const auto submitScene=[&](const std::wstring& path,size_t slot,bool bank) {
                return gGameAudio.submit(path,slot,bank,1,false,false,true,
                    eFrontendAmbience::None,!bank,0,std::nullopt,std::nullopt,std::nullopt,dialogue);
            };
            const std::array<std::string,2> keys{SoundKey(scene.name),
                SoundKey(gNativeCutscene.scene().audioStreamName())};
            for(size_t index=0;index<keys.size()&&!gNativeCutsceneAudio;++index) {
                const auto& key=keys[index];
                if(key.empty()||(index>0&&key==keys[0]))continue;
                if(!gNativeCutsceneAudio)for(const auto& asset:gRetailAssets.files) {
                    if(asset.group!="Audio")continue;
                    const auto path=std::filesystem::path(asset.path);
                    auto extension=path.extension().wstring();
                    std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
                    if(SoundKey(path.stem().u8string())==key&&
                        (extension==L".vb"||extension==L".vag"||extension==L".wav"||extension==L".at3"||extension==L".mp3")) {
                        gNativeCutsceneAudio=submitScene(asset.path,0,false);break;
                    }
                }
                if(!gNativeCutsceneAudio)for(const auto& sample:gNativeAudio.samples)if(sample.key==key) {
                    gNativeCutsceneAudio=submitScene(sample.bankPath,sample.slot,true);break;
                }
            }
            if(!gNativeCutsceneAudio)gSoundStatus="Cutscene audio source not found: "+scene.name;
            else gSoundStatus="Cutscene audio: "+scene.name;
        };
        bool queueLoadedAudio=false;
        if(scene.clearRequest!=gNativeCutsceneAudioClear) {
            gNativeCutsceneAudioClear=scene.clearRequest;++gGraphicsRevision;
            gNativeCutsceneAudioStart=scene.startRequest;
            gCutsceneAudioClock={};gCutsceneMillisecondRemainder=0;
            if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
            gNativeCutsceneAudio.reset();
        }
        if(scene.loadRequest!=gNativeCutsceneAudioLoad) {
            gNativeCutsceneAudioLoad=scene.loadRequest;++gGraphicsRevision;
            gNativeCutsceneAudioStart=scene.startRequest;
            gCutsceneMillisecondRemainder=0.0;
            gCutsceneAudioClock={};
            if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
            gNativeCutsceneAudio.reset();
            queueLoadedAudio=true;
        }
        if(scene.startRequest!=gNativeCutsceneAudioStart) {
            gNativeCutsceneAudioStart=scene.startRequest;
            gCutsceneAudioClock={};gCutsceneMillisecondRemainder=0;
            // # A fresh START reuses a preload, but must restart audio from an earlier playback of the same loaded scene.
            if(!gNativeCutsceneAudio||gNativeCutsceneAudio->requested||
                gNativeCutsceneAudio->started||gNativeCutsceneAudio->finished||
                gNativeCutsceneAudio->failed||gNativeCutsceneAudio->cancelled)queueAudio();
        }
        std::string error;
        const uint32_t elapsed=queueLoadedAudio?0:NativeCutsceneElapsedMilliseconds(seconds);
        extern thread_local bool UltraCutsceneBlend;
        struct AnimationScope {
            bool& enabled;
            bool previous;
            ~AnimationScope(){enabled=previous;}
        } scope{UltraCutsceneBlend,UltraCutsceneBlend};
        UltraCutsceneBlend=gAeroEnabled&&gAeroQuality==4;
        if(!gNativeCutscene.update(elapsed,gMocap,
            gDtzArchive,gMissionEnvironment,error,true,
            gReplacementCutscenePlayerAsset?&*gReplacementCutscenePlayerAsset:nullptr)) {
            gCutsceneStatus=error;
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic=error;
            if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
            gNativeCutsceneAudio.reset();
            gCutsceneAudioClock={};gCutsceneMillisecondRemainder=0;
            scene.playing=false;
            return;
        }
        if(queueLoadedAudio&&scene.loaded)queueAudio();
        if(scene.finished) {
            gMissionEnvironment.restorePlayerAfterCutscene();
            gRuntime.playerFall={};
        }
        if(gNativeCutsceneAudio) {
            gNativeCutsceneAudio->gain=gRuntime.sounds?gSfxVolume:0.0f;
            if(scene.playing)gNativeCutsceneAudio->requested=true;
            if(scene.finished)gNativeCutsceneAudio->cancelled=true;
            if(gNativeCutsceneAudio->failed)
                gSoundStatus="Cutscene audio: "+gNativeCutsceneAudio->diagnostic;
        }
        return;
    }
}
static void finishVcsOpeningMovies() {
    if (StartupFiles.valid() || (MenuArtwork.valid() &&
        MenuArtwork.wait_for(std::chrono::seconds(0)) == std::future_status::timeout)) {
        gWaitingForMenu = true;
        return;
    }
    gWaitingForMenu = false;
    FinishLoadingMenu();
    gOpeningInput.finish();
    gRuntime.paused=gFrontendBootPending;
    gRuntime.pauseMenu=true;
    gFrontend=true;
    // # A held Enter/Start used to skip the final opening movie must not also confirm New Game on the first frame of the retail menu.
    gWaitForInputRelease=true;
    gMenuInputEnabledAt=GetTickCount64()+300ull;
    gNativeTrafficLastTick=FrameTimeSeconds();
    if(gPreview)InvalidateRect(gPreview,nullptr,FALSE);
}

static void startVcsOpeningMovies() {
    gOpeningMovies.stop();
    gOpeningInput.reset();
    if((!gActive&&!gFrontendBootPending)||!gGameMode)return;
    const auto root=std::filesystem::path(gDtzArchive.sourcePath()).parent_path();
    bool pal=false;
    for(const auto& folder:NativeGameFolders(root)) {
        std::error_code error;
        for(std::filesystem::directory_iterator entry(folder,error),end;!error&&entry!=end;entry.increment(error)) {
            auto name=entry->path().filename().u8string();
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char value){return char(std::toupper(value));});
            if(name.rfind("SLES",0)==0||name.rfind("SCES",0)==0)pal=true;
        }
    }
    const auto resolve=[&](const std::string& name) {
        if(gDtzArchive.isPsp())
            return gDtzArchive.resolveGameFile(name,FindPspOpeningMovie(root,name));
        std::filesystem::path fallback;
        for(const auto& asset:gRetailAssets.files) {
            if(asset.group!="Movie")continue;
            auto filename=std::filesystem::path(asset.path).filename().u8string();
            std::transform(filename.begin(),filename.end(),filename.begin(),[](unsigned char value){return char(std::tolower(value));});
            auto wanted=name;
            std::transform(wanted.begin(),wanted.end(),wanted.begin(),[](unsigned char value){return char(std::tolower(value));});
            if(filename==wanted){fallback=asset.path;break;}
        }
        return gDtzArchive.resolveGameFile(name,fallback);
    };
    auto movies=ResolveOpeningMovies(pal,resolve,!gDtzArchive.isPsp());
    gOpeningMovies.begin(std::move(movies));
    if(gOpeningMovies.active()) {
        gRuntime.paused=true;
        gRuntime.pauseMenu=false;
        gFrontend=false;
    }
}

static bool skipVcsCutscene() {
    if(gOpeningMovies.skip()) {
        gOpeningInput.consume();
        if(!gOpeningMovies.active())finishVcsOpeningMovies();
        return true;
    }
    if(gDearImGuiReady&&ImGui::GetCurrentContext()&&
        ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup))return false;
    auto& scene=gMissionEnvironment.cutscene;
    if(!gCutsceneActive&&!scene.playing&&gCutscenePending.empty())return false;
    const bool scripted=scene.playing||gScmCutsceneVideoActive;
    gCutscenePending.clear();
    const bool holdVideo=gCutsceneActive&&scripted;
    if(holdVideo) {
        gCutsceneSkippingVideo=true;
        gCutsceneVideo.setPlaybackPaused(true);
        gCutsceneVideo.setPlaybackGain(0);
    } else {
        gCutsceneVideo.close();gCutsceneActive=false;
        gScmCutsceneVideoActive=false;
    }
    gCutsceneAudio.close();
    if(gNativeCutsceneAudio)gNativeCutsceneAudio->cancelled=true;
    gNativeCutsceneAudio.reset();
    if(scripted) {
        gNativeCutscene.skip(gMissionEnvironment);
        closeVcsPlayTestRadio();gScriptRadio=false;
    }
    gCutsceneAudioClock={};gCutsceneMillisecondRemainder=0;
    gCutsceneStatus="Cutscene skipped.";
    return true;
}
#include "src/audio/SpeechSpeaker.h"
#include "src/audio/NativeSpeechData.h"

static void updateVcsMissionAudio() {
    for(size_t index=0;index<gMissionTickets.size();++index) {
        auto& slot=gMissionEnvironment.audioSlots[index];
        auto& ticket=gMissionTickets[index];
        if(gMissionEnvironment.audioSubsystemEnabled&&!slot.name.empty()&&
            !VcsMissionAudioOwnerAlive(gMissionEnvironment,slot,gRuntime.health>0)) {
            if(ticket)ticket->cancelled=true;
            ticket.reset();slot.finished=true;
            gMissionEnvironment.finishVcsMissionAudioRelease(index);
            gMissionAudioSerials[index]=slot.serial;
            continue;
        }
        if(slot.serial!=gMissionAudioSerials[index]) {
            if(ticket)ticket->cancelled=true;
            ticket.reset();gMissionAudioSerials[index]=slot.serial;
            const auto key=SoundKey(slot.name);
            if(!key.empty()) {
                if(const auto* sample=gNativeAudio.missionSample(slot.name,
                    PreferPspMissionAudio(CAudioMixer::currentAudioMode(),gDtzArchive.isPsp())))
                    ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,1,false,false,false,eFrontendAmbience::None,false);
                if(!ticket) {
                    for(const auto& asset:gRetailAssets.files) {
                        if(asset.group!="Audio")continue;
                        const auto path=std::filesystem::path(asset.path);
                        auto extension=path.extension().wstring();
                        std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
                        if(SoundKey(path.stem().u8string())==key&&
                            (extension==L".wav"||extension==L".vag"||extension==L".vb"||extension==L".mp3"||extension==L".at3")) {
                            ticket=gGameAudio.submit(asset.path,0,false,1,false);break;
                        }
                    }
                }
                if(!ticket)gSoundStatus="Mission audio source not found: "+slot.name;
            }
        }
        if(!ticket) {
            if(!slot.name.empty())
                UpdateMissionAudioSlot(slot,false,true,false,false,false,0);
            else slot.vcsBackendLoading=false;
            if(slot.vcsReleasePending&&gMissionEnvironment.audioSubsystemEnabled) {
                gMissionEnvironment.finishVcsMissionAudioRelease(index);
                gMissionAudioSerials[index]=slot.serial;
            }
            continue;
        }
        const bool victor=VictorSolo(slot);
        ticket->characterVoice=victor||(NpcSolo(slot));
        ticket->victorVoice=victor;
        const bool failed=ticket->failed;
        const bool loaded=ticket->loaded;
        UpdateMissionAudioSlot(slot,loaded,failed,ticket->finished,
            ticket->started,!loaded&&!failed&&!ticket->cancelled,ticket->durationMilliseconds);
        if(slot.vcsReleasePending&&!slot.vcsBackendLoading&&gMissionEnvironment.audioSubsystemEnabled) {
            ticket->cancelled=true;ticket.reset();
            gMissionEnvironment.finishVcsMissionAudioRelease(index);
            gMissionAudioSerials[index]=slot.serial;
            continue;
        }
        if(slot.vcsReleasePending)continue;
        if(slot.finished&&slot.playbackStarted&&gMissionEnvironment.audioSubsystemEnabled&&
            gMissionEnvironment.vcsMissionAudioAutoRelease(index)) {
            ticket->cancelled=true;ticket.reset();
            gMissionEnvironment.finishVcsMissionAudioRelease(index);
            gMissionAudioSerials[index]=slot.serial;
            continue;
        }
        const float distanceGain=slot.positioned?std::clamp(1.0f-
            GameAudioDistance({slot.x,slot.y,slot.z})/100.0f,0.0f,1.0f):1.0f;
        ticket->balance=slot.positioned?GameAudioBalance({slot.x,slot.y,slot.z}):0.0f;
        ticket->positionedSound=slot.positioned;
        ticket->gain=gRuntime.sounds?distanceGain*gSfxVolume:0.0f;
        ticket->paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
        if(slot.play)ticket->requested=true;
        if(ticket->failed)gSoundStatus="Mission audio '"+slot.name+"': "+ticket->diagnostic;
    }
}

static void updateVcsContinuousSounds() {
    CResprayMotors::Sounds frame;
    const auto& sounds = gResprayMotors.mix(gMissionEnvironment, frame);
    for (auto iterator = gContinuousVoices.begin(); iterator != gContinuousVoices.end();) {
        const auto event = sounds.find(iterator->first);
        if (event == sounds.end() || event->second.id != iterator->second.id) {
            if (iterator->second.ticket) {
                iterator->second.ticket->cancelled = true;
            }
            iterator = gContinuousVoices.erase(iterator);
        } else {
            ++iterator;
        }
    }
    for (const auto& entry : sounds) {
        const auto& sound = entry.second;
        const bool vcs = gMissionVm.vcs;
        const auto definition = entry.first < 0 ? ResprayMotorSound(vcs) :
            VcsContinuousSound(sound.id);
        if(definition.nativeSilent)continue;
        const auto* sample = definition.sampleName ? gNativeAudio.namedVehicleSample(definition.sampleName) :
            definition.sample < 0 ? nullptr : gNativeAudio.vcsSharedSample(definition.bank,
            size_t(definition.sample),gDtzArchive.isPsp());
        if (!sample) {
            continue;
        }
        auto& voice = gContinuousVoices[entry.first];
        voice.id = sound.id;
        if (!voice.ticket) {
            voice.ticket = gGameAudio.submit(sample->bankPath, sample->slot, true, 0, true, true);
            if (definition.frequency > 0 && sample->frequency > 0) {
                voice.ticket->pitch = definition.frequency / float(sample->frequency);
            }
        }
        const float distance=GameAudioDistance({sound.position[0],sound.position[1],sound.position[2]});
        voice.ticket->gain = gRuntime.sounds ? ScriptSoundGain(definition, distance)*gSfxVolume : 0;
        voice.ticket->paused = gRuntime.paused || gRuntime.pauseMenu || gDebugMenuOpen;
        if (voice.ticket->failed) {
            gSoundStatus = "Continuous sound " + std::to_string(sound.id) + ": " + voice.ticket->diagnostic;
        }
    }
}

static void playVcsScriptSounds() {
    for(size_t slot=0;slot<gSoundTickets.size();++slot) {
        auto& ticket=gSoundTickets[slot];
        auto& severed = gSeveredVoiceEvents[slot];
        if (severed) {
            if (!ticket || ticket->finished || ticket->reactionSpeaker != severed->speakerIdentity)
                severed.reset();
            else if (gCutsceneActive || gMissionEnvironment.cutscene.playing ||
                !gMissionEnvironment.audioSubsystemEnabled ||
                (gMissionEnvironment.vcsAudioServiceSuppressed) ||
                !CurrentSeveredVoice(gRuntime,gMissionEnvironment,*severed,!ticket->started)) {
                ticket->cancelled = true;
                severed.reset();
            } else {
                ticket->balance=GameAudioBalance(severed->position);
                ticket->gain=severed->volume*gSfxVolume*
                    DismembermentScreamGain(GameAudioDistance(severed->position));
            }
        }
        if(ticket)ticket->paused=gRuntime.paused||
            (!gSoundTicketFrontend[slot]&&
                (gRuntime.pauseMenu||gDebugMenuOpen));
    }
    auto sounds=std::move(gMissionEnvironment.scriptSounds);
    gMissionEnvironment.scriptSounds.clear();
    if(gMissionEnvironment.vcsAudioServiceSuppressed) {
        for(const auto& event:sounds)if(event.vcsVehicle039a||event.vcsVehicleAudioEvent>=0||
            (event.frontend&&VcsFrontendUsesAudioRandom(event.id))||
            (!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id)))
            gMissionEnvironment.scriptSounds.push_back(event);
        sounds.erase(std::remove_if(sounds.begin(),sounds.end(),
            [](const auto& event) {return event.vcsVehicle039a||event.vcsVehicleAudioEvent>=0||
                (event.frontend&&VcsFrontendUsesAudioRandom(event.id))||
                (!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id));}),sounds.end());
    }
    if(!gActive||!gMissionEnvironment.audioSubsystemEnabled)return;
    if(!gRuntime.sounds) {
        if(VcsAudioEventAdmitted(
            gMissionEnvironment.audioSubsystemEnabled,gMissionEnvironment.vcsAudioServiceSuppressed))
            for(const auto& event:sounds) {
                if(event.vcsVehicle039a)Vcs039aVehicleSound(gVcsAudioRandom);
                else if(event.vcsVehicleAudioEvent>=0)
                    VcsSuspensionScriptSound(uint16_t(event.vcsVehicleAudioEvent),gVcsAudioRandom);
                else if(event.frontend&&gMissionEnvironment.frontendAudioEnabled&&
                    VcsFrontendUsesAudioRandom(event.id)) {
                    auto definition=VcsPrepareSharedFrontendSound(event.id,gVcsAudioRandom,event.frontendParameter);
                    const auto* sample=gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp());
                    VcsFinishSharedFrontendSound(definition,event.id,gVcsAudioRandom,
                        sample?sample->frequency:0);
                }
                else if(!event.frontend&&VcsScriptSoundUsesAudioRandom(event.id)) {
                    auto definition=VcsScriptSound(event.id);
                    VcsPrepareScriptAudioRandom(definition,event.id,gVcsAudioRandom);
                    const auto* sample=definition.sample>=0?gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp()):nullptr;
                    VcsApplyScriptAudioRandom(definition,event.id,gVcsAudioRandom,sample?sample->frequency:0);
                }
            }
        return;
    }
    for(const auto& event:sounds) {
        const bool vcs=gDtzArchive.gameVariant()==eDtzGameVariant::Vcs;
        const bool sharedFrontend=event.frontend&&VcsFrontendUsesAudioRandom(event.id);
        if(sharedFrontend&&!gMissionEnvironment.frontendAudioEnabled)continue;
        auto definition=sharedFrontend?VcsPrepareSharedFrontendSound(event.id,gVcsAudioRandom,event.frontendParameter):
            event.resprayGarageDoor?ResprayDoorSound(vcs,event.id):
            event.vcsVehicle039a?Vcs039aVehicleSound(gVcsAudioRandom):
            event.vcsVehicleAudioEvent>=0?VcsSuspensionScriptSound(uint16_t(event.vcsVehicleAudioEvent),gVcsAudioRandom):
            MissionEventSound(vcs,event.id,event.frontend,
                gAudioVariation++,gRuntime.groundSurface);
        if(sharedFrontend) {
            const auto* source=gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp());
            VcsFinishSharedFrontendSound(definition,event.id,gVcsAudioRandom,
                source?source->frequency:0);
        }
        if(!event.frontend&&!event.vcsVehicle039a&&event.vcsVehicleAudioEvent<0&&
            VcsScriptSoundUsesAudioRandom(event.id)) {
            VcsPrepareScriptAudioRandom(definition,event.id,gVcsAudioRandom);
            const auto* source=definition.sample>=0?gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp()):nullptr;
            VcsApplyScriptAudioRandom(definition,event.id,gVcsAudioRandom,source?source->frequency:0);
        }
        if(definition.nativeSilent||gGameStart.suppressOpeningGate(gGameMode,event))continue;
        const auto* sample=definition.sampleName?
            gNativeAudio.namedVehicleSample(definition.sampleName):
            definition.sample<0?nullptr:gNativeAudio.vcsSharedSample(definition.bank,size_t(definition.sample),gDtzArchive.isPsp());
        if(!sample) {
            ++gUnresolvedAudio;
            gSoundStatus="Script sound unavailable: "+std::to_string(event.id);
            continue;
        }
        float gain=definition.volume*gSfxVolume;
        if(definition.positioned) {
            const float distance=GameAudioDistance({event.position[0],event.position[1],event.position[2]});
            gain=ScriptSoundGain(definition,distance)*gSfxVolume;
        }
        if(gain<=0)continue;
        size_t slot=0;
        for(;slot<gSoundTickets.size();++slot)
            if(!gSoundTickets[slot]||gSoundTickets[slot]->finished)break;
        if(slot==gSoundTickets.size()) {
            slot=size_t(std::min_element(gSfxPriorities.begin(),gSfxPriorities.end())-
                gSfxPriorities.begin());
            if(gSfxPriorities[slot]>2)continue;
        }
        if(gSoundTickets[slot])gSoundTickets[slot]->cancelled=true;
        auto ticket=gGameAudio.submit(sample->bankPath,sample->slot,true,gain,false,false,false,
            event.frontend&&(event.id==196||event.id==197||event.id==198)?
                eFrontendAmbience::Menu:eFrontendAmbience::None,!event.frontend,
            event.frontend ? event.id : 0);
        if(definition.frequency>0&&sample->frequency>0)
            ticket->pitch=definition.frequency/float(sample->frequency);
        ticket->paused=gRuntime.paused||(gRuntime.pauseMenu&&!event.frontend)||
            (gDebugMenuOpen&&!event.frontend);
        ticket->requested=true;
        gSoundTickets[slot]=std::move(ticket);
        gSoundTicketFrontend[slot]=event.frontend;
        gSfxPriorities[slot]=2;
    }
}

static void serviceVcsWeaponLoops() {
    const bool allowed=gRuntime.sounds&&
        gMissionEnvironment.audioSubsystemEnabled&&
        (!gMissionEnvironment.vcsAudioServiceSuppressed)&&
        !gMissionEnvironment.cutscene.playing&&!gCutsceneActive;
    for(auto& voice:gWeaponLoops)if(voice.ticket) {
        if(!allowed||!voice.state.live(gRuntime.elapsed)||voice.ticket->failed||voice.ticket->finished) {
            voice.ticket->cancelled=true;voice={};
        } else voice.ticket->paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
    }
}

static void stopVcsGrappleVoice(uint64_t identity) {
    for(auto& ticket:gSoundTickets) {
        if(!ticket||!GrappleVoiceMatches(*ticket,identity))continue;
        ticket->cancelled=true;
        ticket.reset();
    }
}

static void playVcsRuntimeSounds() {
    gGameAudio.setHighVoices(gRuntime.cheats.headMode==eHeadMode::TinyWorld);
    auto events=std::move(gRuntime.soundEvents);gRuntime.soundEvents.clear();
    gGameStart.discardSpawnFootsteps(gGameMode,events);
    if(!gActive) {
        gMissionEnvironment.scriptSounds.clear();
        cancelVcsGameSounds();
        for(auto& voice:gSfxVoices) if(voice.isPlaying()) voice.stop();
        if(gSoundPlayer.isPlaying()) gSoundPlayer.stop();
        return;
    }
    {
        auto& world=gMissionEnvironment;
        gVcsAudioRandom.service([] {return gMissionEnvironment.nextNativeRandom();},
            world.vcsAudioServiceSuppressed);
    }
    updateVcsMissionAudio();
    serviceVcsWeaponLoops();
    updateVcsWaterCannonAudio();
    updateVcsPoliceHeliAudio();
    playVcsScriptSounds();
    updateVcsContinuousSounds();
    gCutsceneAudio.setPlaybackGain(gRuntime.sounds?gSfxVolume:0.0f);
    gCutsceneVideo.setPlaybackGain(gRuntime.sounds?gSfxVolume:0.0f);
    if(gNativeCutsceneAudio) {
        gNativeCutsceneAudio->gain=gRuntime.sounds?gSfxVolume:0.0f;
        gNativeCutsceneAudio->paused=gRuntime.paused||
            gRuntime.pauseMenu||gDebugMenuOpen;
    }
    if(!gRuntime.sounds) {
        if(VcsAudioEventAdmitted(
            gMissionEnvironment.audioSubsystemEnabled,
            gMissionEnvironment.vcsAudioServiceSuppressed))
            for(const auto& event:events)
                if(IsPedContactSound(event))
                    ResolveVcsPedContactAudio(gNativeAudio,event,
                        gRuntime.groundSurface,gDtzArchive.isPsp(),gVcsAudioRandom);
        clearVcsPendingCharacterSpeech();
        for(auto& ticket:gSoundTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
        for(auto& ticket:gSpeechTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
        for(auto& entry:gMissionSpeechTickets)if(entry.second)entry.second->cancelled=true;
        gMissionSpeechTickets.clear();
        for(auto& voice:gSfxVoices) if(voice.isPlaying()) voice.stop();
        if(gSoundPlayer.isPlaying())gSoundPlayer.stop();
        return;
    }
    if(gMissionEnvironment.cutscene.playing||gCutsceneActive) {
        for(const auto& event:events)
            if(event.type==eSound::GrappleScreamStop)
                stopVcsGrappleVoice(event.speakerIdentity);
        clearVcsPendingCharacterSpeech();
        for(auto& ticket:gSpeechTickets) {if(ticket)ticket->cancelled=true;ticket.reset();}
        for(auto& entry:gMissionSpeechTickets)if(entry.second)entry.second->cancelled=true;
        gMissionSpeechTickets.clear();
        return;
    }
    if(!gRuntime.paused&&!gRuntime.pauseMenu&&!gDebugMenuOpen)
        gCharacterSpeechCamera.update(gCamera.eye.x,gCamera.eye.y,gCamera.eye.z,
            gMissionEnvironment.gameMilliseconds);
    updateVcsSpeechTickets();
    for(const auto& event:events) {
        if(event.type==eSound::GrappleScreamStop) {
            stopVcsGrappleVoice(event.speakerIdentity);
            continue;
        }
        const bool dismembermentScream=event.type==eSound::DismembermentScream;
        const bool grappleScream=GrappleVoiceCue(event.type);
        const bool characterScream=dismembermentScream||grappleScream;
        const CNativeSoundSample* screamSample=nullptr;
        const CNativeSoundSample* headCrack=nullptr;
        if(grappleScream) {
            if(gDebugMenuOpen||gCutsceneActive)continue;
            screamSample=ResolveGrappleScream(gNativeAudio,gRuntime,
                gMissionEnvironment,gNativePedestrians,event,gDtzArchive.isPsp(),gAudioVariation++);
            if(!screamSample){++gUnresolvedAudio;continue;}
        } else if(dismembermentScream) {
            if(event.severedHeadVoice) {
                if(gRuntime.paused || gRuntime.pauseMenu || gDebugMenuOpen ||
                    !CurrentSeveredVoice(gRuntime,gMissionEnvironment,event))continue;
                interruptVcsCharacterSpeech(event.speakerIdentity);
                for(auto& voice:gSoundTickets)
                    if(voice && voice->reactionSpeaker == event.speakerIdentity)voice->cancelled=true;
            }
            if(!gMissionEnvironment.audioSubsystemEnabled||
                (gMissionEnvironment.vcsAudioServiceSuppressed))continue;
            screamSample=ResolveDismembermentScream(gNativeAudio,event,
                gMissionVm.vcs,gDtzArchive.isPsp(),gAudioVariation++);
            if(event.severedHeadCrack)
                headCrack=ResolveHeadCrack(gNativeAudio,gMissionVm.vcs,gDtzArchive.isPsp());
            if(!screamSample && !headCrack) {++gUnresolvedAudio;continue;}
            if(!event.severedHeadVoice)interruptVcsCharacterSpeech(event.speakerIdentity);
        }
        const bool nativePlayerDeath=IsPlayerDeathSound(event,gMissionVm.vcs);
        if(event.nativeSpeech>=0) {
            playVcsNativeSpeech(event.speaker,uint16_t(event.nativeSpeech),event.speakerIdentity);
            continue;
        }
        if(event.type==eSound::Damage&&!nativePlayerDeath)continue;
        const bool nativeTyreCue=IsTyreSound(event);
        if(nativeTyreCue&&(!gMissionEnvironment.audioSubsystemEnabled||
            (gMissionEnvironment.vcsAudioServiceSuppressed)))continue;
        if(event.type==eSound::MeleeSwing)
            playVcsNativeSpeech(event.speaker,uint16_t(eSpeechEvent::Attack),event.speakerIdentity);
        if(event.type==eSound::WeaponShot)
            playVcsNativeSpeech(event.speaker,uint16_t(eSpeechEvent::Shoot),event.speakerIdentity);
        const bool nativePedContact=IsPedContactSound(event);
        if(nativePedContact&&!VcsAudioEventAdmitted(
            gMissionEnvironment.audioSubsystemEnabled,
            gMissionEnvironment.vcsAudioServiceSuppressed))continue;
        const auto pedContact=nativePedContact?ResolveVcsPedContactAudio(
            gNativeAudio,event,gRuntime.groundSurface,gDtzArchive.isPsp(),
            gVcsAudioRandom):CPedContactAudio{};
        if(nativePlayerDeath&&(!gMissionEnvironment.audioSubsystemEnabled||
            (gMissionEnvironment.vcsAudioServiceSuppressed)))continue;
        const auto deathSound=nativePlayerDeath?ResolvePlayerDeathAudio(gNativeAudio,
            gMissionVm.vcs,gDtzArchive.isPsp(),
            gVcsAudioRandom):CPlayerDeathAudio{};
        const bool nativeCarjackImpact=IsVehicleCarjackImpactSound(event,gMissionVm.vcs);
        if(nativeCarjackImpact&&(!gMissionEnvironment.audioSubsystemEnabled||
            (gMissionEnvironment.vcsAudioServiceSuppressed)))continue;
        const auto carjackImpact=nativeCarjackImpact?ResolveVehicleCarjackImpactAudio(
            gNativeAudio,event,gMissionVm.vcs,gDtzArchive.isPsp(),
            gVcsAudioRandom):CCarjackImpactAudio{};
        bool nativePedSample=false;
        bool vocalReaction=false;
        const size_t type=size_t(event.type);
        if(type>=gSoundPaths.size()) continue;
        std::wstring path=gSoundPaths[type];int sample=gSoundClips[type];
        if(characterScream) {
            const auto* primary=screamSample?screamSample:headCrack;
            path=primary->bankPath;sample=int(primary->slot);
        }
        CVehicleTyreAudio tyreSound;
        if(nativeTyreCue) {
            const bool bike=event.vehicle>=0&&size_t(event.vehicle)<gRuntime.vehicles.size()&&
                gRuntime.vehicles[size_t(event.vehicle)].nativeDefinition.twoWheels();
            tyreSound=ResolveVehicleTyreAudio(gNativeAudio,event,
                gMissionVm.vcs,gDtzArchive.isPsp(),bike,
                gVcsAudioRandom);
            if(!tyreSound.sample) {++gUnresolvedAudio;continue;}
            path=tyreSound.sample->bankPath;sample=int(tyreSound.sample->slot);
        }
        if(nativePlayerDeath) {
            if(!deathSound.sample) {++gUnresolvedAudio;continue;}
            path=deathSound.sample->bankPath;sample=int(deathSound.sample->slot);
        }
        if(nativeCarjackImpact) {
            if(!carjackImpact.sample) {++gUnresolvedAudio;continue;}
            path=carjackImpact.sample->bankPath;sample=int(carjackImpact.sample->slot);
        }
        const bool nativeVehicleCue=IsVehicleEntrySound(event.type);
        if(nativeVehicleCue&&(!gMissionEnvironment.audioSubsystemEnabled||
            (gMissionEnvironment.vcsAudioServiceSuppressed)))continue;
        if(nativeVehicleCue) {
            path.clear();
            sample=-1;
        }
        CVehicleDoorAudio doorSound;
        if ((event.type == eSound::VehicleDoorOpen ||
             event.type == eSound::VehicleDoorClose) && event.vehicle >= 0 &&
             size_t(event.vehicle) < gRuntime.vehicles.size()) {
            const auto& definition=gRuntime.vehicles[size_t(event.vehicle)].nativeDefinition;
            doorSound=ResolveVehicleDoorAudio(gNativeAudio,definition,
                event.type == eSound::VehicleDoorOpen,gDtzArchive.isPsp(),
                gVcsAudioRandom);
            const auto* native=doorSound.sample;
            if(native) {path=native->bankPath;sample=int(native->slot);}
        }
        if (event.type == eSound::VehicleStarter && event.vehicle >= 0 &&
            size_t(event.vehicle) < gRuntime.vehicles.size()) {
            const auto& definition=gRuntime.vehicles[size_t(event.vehicle)].nativeDefinition;
            if (const auto* native=gNativeAudio.vehicleStartSound(definition,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?int(gDtzArchive.isPsp()):-1)) {
                path=native->bankPath;sample=int(native->slot);
            }
        }
        if (event.type == eSound::VehicleAlarm && event.vehicle >= 0 &&
            size_t(event.vehicle) < gRuntime.vehicles.size()) {
            const auto& definition = gRuntime.vehicles[size_t(event.vehicle)].nativeDefinition;
            const auto* horn = definition.hasNativeAudio ? gNativeAudio.vcsVehicleSample(definition.hornSample,gDtzArchive.isPsp()) :
                gNativeAudio.vehicleNoise(true,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?int(gDtzArchive.isPsp()):-1);
            if (horn) {
                path = horn->bankPath;
                sample = int(horn->slot);
            }
        }
        std::string weapon;
        int nativeWeaponId=-1;
        float nativeWeaponPitch=1.0f;
        bool nativeWeaponSample=false;
        bool nativeMeleeSample=false;
        CMeleeSwingMix swingMix;
        if(event.weapon>=0&&size_t(event.weapon)<gRuntime.weapons.size()) {
            weapon=gRuntime.weapons[size_t(event.weapon)].name;
            nativeWeaponId=gRuntime.weapons[size_t(event.weapon)].nativeId;
        }
        if (event.type==eSound::Melee || event.type==eSound::MeleeSwing) {
            if (!gMissionEnvironment.audioSubsystemEnabled ||
                (gMissionEnvironment.vcsAudioServiceSuppressed)) continue;
        }
        if (event.type==eSound::Melee && path.empty() && !nativeCarjackImpact) {
            if (const auto* hit=MeleeContactSample(gNativeAudio,event,gMissionVm.vcs,
                gDtzArchive.isPsp(),nativeWeaponId,gAudioVariation++)) {
                path=hit->bankPath;
                sample=int(hit->slot);
                nativeMeleeSample=true;
                if(event.nativePedAudioEvent==0x36)
                    swingMix=MeleeSwingMix(nativeWeaponId,hit->frequency,GameAudioDistance(event.position),
                        gVcsAudioRandom,event.nativePedAudioEvent);
            }
        }
        const bool nativeVcsWeapon=nativeWeaponId>=0&&
            (gDtzArchive.isPsp()||(nativeWeaponId>=18&&nativeWeaponId<38&&
                gNativeAudio.vcsSample(0,1,false)!=nullptr));
        const bool nativeWeaponCue=(nativeVcsWeapon)&&
            (event.type==eSound::WeaponShot||event.type==eSound::WeaponReload);
        if(nativeWeaponCue&&!VcsAudioEventAdmitted(gMissionEnvironment.audioSubsystemEnabled,
            gMissionEnvironment.vcsAudioServiceSuppressed))continue;
        if((event.type==eSound::WeaponShot||event.type==eSound::WeaponReload)&&!weapon.empty()) {
            auto expected=weapon+(event.type==eSound::WeaponShot?"_fire":"_reload");
            std::transform(expected.begin(),expected.end(),expected.begin(),[](unsigned char c){return char(std::tolower(c));});
            const auto found=gNamedSounds.find(expected);
            if(found!=gNamedSounds.end()) {path=found->second;sample=0;}
        }
        if(event.type==eSound::Footstep) {
            const auto found=gNamedSounds.find("footstep_surface_"+std::to_string(event.surface));
            if(found!=gNamedSounds.end()) {path=found->second;sample=0;}
        }
        if(event.type==eSound::Damage&&!nativePlayerDeath) {
            bool female=false;
            if(event.speaker>=0&&size_t(event.speaker)<gRuntime.pedestrians.size()) {
                const auto& stats=gRuntime.pedestrians[size_t(event.speaker)].stats;
                female=stats.valid&&(stats.pedType==5||stats.pedType==20);
            }
            const auto reactions=gNativeAudio.characterReaction(female,event.fatal,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?int(gDtzArchive.isPsp()):-1);
            if(!reactions.empty()) {
                const auto* source=reactions[gAudioVariation++%reactions.size()];
                path=source->bankPath;sample=int(source->slot);
                vocalReaction=true;
            }
        }
        if(path.empty()&&nativePedContact) {
            if(!pedContact.sample) {++gUnresolvedAudio;continue;}
            path=pedContact.sample->bankPath;
            sample=int(pedContact.sample->slot);
            nativePedSample=true;
        }
        // # FinishLaunchCB has no native one-shot. A configured jump file remains usable.
        if(path.empty()&&event.type==eSound::Jump)continue;
        if (path.empty()) {
            std::string material;
            if (event.type == eSound::Footstep) {
                float height = 0;
                if (NativeWaterHeight(gDtzArchive.nativeWorld(), gPlayerWorldX, gPlayerWorldY, height) &&
                    std::fabs(gPlayerWorldZ-height) < 0.3f) material = "water";
            }
            const auto matches = gNativeAudio.event(event.type,weapon,material,
                gDtzArchive.gameVariant()==eDtzGameVariant::Vcs?int(gDtzArchive.isPsp()):-1,
                nativeWeaponId,event.nativePedAudioEvent);
            if (!matches.empty()) {
                const auto* source = matches[gAudioVariation++ % matches.size()];
                path = source->bankPath;
                sample = int(source->slot);
                nativeMeleeSample=event.type==eSound::Melee || event.type==eSound::MeleeSwing;
                if(event.type==eSound::MeleeSwing)
                    swingMix=MeleeSwingMix(nativeWeaponId,source->frequency,GameAudioDistance(event.position),
                        gVcsAudioRandom,event.nativePedAudioEvent);
                nativeWeaponSample=nativeWeaponCue;
                if(nativeWeaponSample)nativeWeaponPitch=VcsWeaponPitch(event.type,nativeWeaponId,gDtzArchive.isPsp(),*source);
            }
        }
        if(path.empty()&&nativeWeaponCue)continue;
        if(path.empty()) {++gUnresolvedAudio;continue;}
        float gain=event.volume*gSfxVolume;
        if(nativeMeleeSample && (event.type==eSound::MeleeSwing ||
            event.nativePedAudioEvent==0x36)) {
            gain*=swingMix.gain;
        } else if(grappleScream) {
            gain*=GrappleScreamGain(event.speaker,GameAudioDistance(event.position));
        } else if(dismembermentScream) {
            gain*=DismembermentScreamGain(GameAudioDistance(event.position));
        } else if(nativePlayerDeath) {
            gain*=PlayerDeathSoundGain(deathSound,GameAudioDistance(event.position));
        } else if(nativeCarjackImpact) {
            gain*=VehicleCarjackImpactGain(carjackImpact,GameAudioDistance(event.position));
        } else if(nativePedSample) {
            gain*=VcsPedContactGain(pedContact.native,
                GameAudioDistance(event.position));
        } else if(doorSound.sample) {
            gain*=VehicleDoorSoundGain(doorSound,GameAudioDistance(event.position));
        } else if(event.type==eSound::VehicleStarter&&gDtzArchive.isPsp()) {
            gain*=VehicleStarterSoundGain(true,true,GameAudioDistance(event.position));
        } else if(tyreSound.sample) {
            gain*=VehicleTyreSoundGain(tyreSound,GameAudioDistance(event.position));
        } else if(event.positioned) {
            const float distance=GameAudioDistance(event.position);
            gain*=std::clamp(1.0f-distance/100.0f,0.0f,1.0f);
        }
        if((event.severedHeadVoice||nativePedSample||tyreSound.sample||nativeCarjackImpact)?gain<=0:gain<0.02f) continue;
        if(nativeWeaponSample&&(VcsWeaponEvent(event.type,nativeWeaponId,gDtzArchive.isPsp()).looping)) {
            auto voice=std::find_if(gWeaponLoops.begin(),gWeaponLoops.end(),[&](const auto& entry) {
                return entry.ticket&&entry.state.matches(event.speakerIdentity,event.speaker);
            });
            if(voice==gWeaponLoops.end())voice=std::find_if(gWeaponLoops.begin(),gWeaponLoops.end(),
                [](const auto& entry){return !entry.ticket;});
            if(voice==gWeaponLoops.end())continue;
            if(!voice->ticket)voice->ticket=gGameAudio.submit(path,size_t(sample),true,gain,false,true);
            voice->state.refresh(event.speakerIdentity,event.speaker,gRuntime.elapsed,
                gRuntime.weapons[size_t(event.weapon)].interval);
            voice->ticket->gain=gain;
            voice->ticket->paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
            voice->ticket->requested=true;
            continue;
        }
        if(grappleScream) {
            if(!std::isfinite(gain)||gain<=0)continue;
            stopVcsGrappleVoice(event.speakerIdentity);
        }
        const int priority=nativeCarjackImpact?3:EffectSoundPriority(event.type);
        size_t selected=SIZE_MAX;
        for(size_t index=0;index<gSfxVoices.size();++index)
            if(!gSoundTickets[index]||gSoundTickets[index]->finished) {selected=index;break;}
        if(selected==SIZE_MAX) {
            for(size_t index=0; index<gSoundTickets.size(); ++index) {
                const auto& owner=gSeveredVoiceEvents[index];
                const auto& ticket=gSoundTickets[index];
                if(ticket->grappleScream&&!ticket->cancelled)continue;
                if(owner && ticket->reactionSpeaker==owner->speakerIdentity && !ticket->cancelled)continue;
                if(gSfxPriorities[index]<=priority &&
                    (selected==SIZE_MAX || gSfxPriorities[index]<gSfxPriorities[selected]))selected=index;
            }
            if(selected==SIZE_MAX)continue;
        }
        if(grappleScream)interruptVcsCharacterSpeech(event.speakerIdentity);
        if(gSoundTickets[selected])gSoundTickets[selected]->cancelled=true;
        auto extension=std::filesystem::path(path).extension().wstring();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});
        const bool nativeOneShot=vocalReaction||nativeMeleeSample||characterScream||nativePedSample||nativePlayerDeath||nativeCarjackImpact||doorSound.sample||tyreSound.sample||nativeWeaponSample;
        const bool bank=nativeOneShot||extension==L".sdt";
        std::string error;
        std::optional<CSeveredVoicePlayback> severedPlayback;
        if(event.severedHeadVoice) {
            auto& playback=severedPlayback.emplace();
            playback.hasVoice=screamSample!=nullptr;
            playback.highVoice=playback.hasVoice&&gRuntime.cheats.headMode==eHeadMode::TinyWorld;
            if(headCrack) {
                const uint32_t variation=uint32_t(event.speakerIdentity)^gMissionEnvironment.gameMilliseconds;
                const auto box=VcsScriptSound(81,variation);
                playback.boxBank=headCrack->bankPath;playback.boxSlot=headCrack->slot;
                playback.boxRate=uint32_t(box.frequency);playback.boxGain=box.volume;
            }
            gSeveredVoiceEvents[selected]=event;
        } else gSeveredVoiceEvents[selected].reset();
        // # Prioritize attack cues and cut them at impact without a reverb tail.
        const bool timedVoice=event.severedHeadVoice||grappleScream;
        std::optional<float> initialBalance;
        if(event.severedHeadVoice||(grappleScream&&event.speaker>=0))
            initialBalance=GameAudioBalance(event.position);
        gSoundTickets[selected]=gGameAudio.submit(path,size_t(std::max(0,sample)),bank,gain,
            !nativeOneShot,false,timedVoice,eFrontendAmbience::None,!timedVoice,0,
            std::move(severedPlayback),initialBalance);
        if(nativeOneShot) {
            auto& ticket=gSoundTickets[selected];
            ticket->characterVoice=vocalReaction||(screamSample&&!event.severedHeadVoice);
            if (characterScream) {
                ticket->reactionSpeaker=event.speakerIdentity;
                ticket->grappleScream=grappleScream;
                ticket->trackSpeech=!event.severedHeadVoice;
                if(!event.severedHeadVoice) {
                    const auto actor=ResolveCharacterSpeechActor(gRuntime,gMissionEnvironment,
                        gNativePedestrians,{},event.speaker,event.speakerIdentity);
                    ticket->victorVoice=actor.valid&&actor.player;
                }
            }
            if(nativePlayerDeath)ticket->victorVoice=true;
            ticket->pitch=nativeMeleeSample?swingMix.pitch:characterScream?1.0f:nativeCarjackImpact?carjackImpact.pitch:nativeWeaponSample?nativeWeaponPitch:nativePlayerDeath?deathSound.pitch:doorSound.sample?doorSound.pitch:
                tyreSound.sample?tyreSound.pitch:pedContact.pitch;
            ticket->paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
            ticket->requested=true;
        }
        gSoundTicketFrontend[selected]=false;
        gSfxPriorities[selected]=priority;
    }
    serviceVcsCharacterSpeech();
}
