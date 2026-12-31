// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

bool CGameFrame::updateWorld(HWND hwnd, double frameTime, bool foreground, CSimulationTimer& simulationTimer) {
    if (gActive) {
        gRuntime.aeroLowScreenDroplets=gAeroEnabled&&gAeroQuality==0;
        gRuntime.aeroUltraHighScreenDroplets=gAeroEnabled&&gAeroQuality==4;
        gRuntime.windVelocity={gStoriesSky.state().windX,gStoriesSky.state().windY,0.0f};
        gPlayerCameraEnabled = true;
        const float frameElapsedSeconds = gNativeTrafficLastTick > 0 ?
            float(std::max(frameTime - gNativeTrafficLastTick, 0.0)) : 0;
        const float timeScale=DebugRender.enabled?std::max(0.0f,DebugRender.timeScale):1.0f;
        const float frameSeconds=std::min(frameElapsedSeconds,0.1f)*timeScale;
        float seconds=frameSeconds;
        gNativeTrafficLastTick = frameTime;
        if (!gDebugMenuOpen && !gOpeningMovies.active()&&
            (!gCutsceneActive||gCutsceneSkippingVideo) &&
            !gRuntime.pauseMenu && !gRuntime.paused) {
            simulationTimer.switchTo(gSimulationStages.missionHost);
            gCrashStage.store("mission update",std::memory_order_relaxed);
            auto& environment=gMissionEnvironment;
            if (!prepareVcsScripts(hwnd, foreground, environment)) return false;
            const revcs::Scripts scripts{environment, gMissionVm, gMissionProgram,
                gGameScm, gRuntime, gMissionVm.vcs};
            const uint32_t missionFrameMilliseconds = scripts.advanceClock(frameSeconds,
                gMissionMillisecondsRemainder);
            UpdateAnimatedEmpireEntities(environment,
                gCamera.initialized?gCamera.eye.x:gPlayerWorldX,
                gCamera.initialized?gCamera.eye.y:gPlayerWorldY);
            for(const auto& entry:environment.missionCharacters)
                beforeMissionCharacterPositions.emplace(entry.first,
                    MissionTravelStart(entry.second,gMissionCharacterBlends[entry.first]));
            simulationTimer.switchTo(gSimulationStages.scripts);
            startVcsEmpireJob();
            if (!scripts.process(missionFrameMilliseconds, false)) {
                CancelIdleCamera(gCamera, {gPlayerWorldX, gPlayerWorldY, gPlayerWorldZ});
                gNativeTrafficLastTick = gPlayerCameraLastTick = gAnimLastTick = gStoriesSkyLastTick = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return false;
            }
            if (gMissionVm.scriptStoppedWithError()) {
                gGameStart.cancel();
                ReleaseFailedMissionPresentation(environment);
                gStatus = gMissionVm.diagnostic;
                setStatus(widen(gStatus));
                InvalidateRect(hwnd, nullptr, FALSE);
                return false;
            }
            HoldIntroMissionForRestart(environment,
                gMissionProgram,gMissionVm,gGameScm);
            gameSceneAdvanced=gGameMode;
            seconds=environment.nativeScriptTimeStep*0.02f;
            updateMissionCharacterMovement(seconds);
            if(gMissionProgram.consumeMissionCleanupRequests(gMissionVm)) {
                gRuntime.manualAimActive=false;gRuntime.manualAimMode=0;
                gCamera.manualAimActive=false;gCamera.manualAimHit=false;
                gCameraRefocusRequested=true;
            }
            gRuntime.statistics=environment.statistics;
            gRuntime.modelsKilledByPlayer=environment.modelsKilledByPlayer;
            if(!applyVcsBuildingSwaps()) {
                gStatus=gMissionVm.diagnostic;
                gActive=false;
                gPlayerCameraEnabled=false;
                setStatus(widen(gStatus));
                return false;
            }
            simulationTimer.switchTo(gSimulationStages.streaming);
            gCrashStage.store("streaming mission models",std::memory_order_relaxed);
            CFrameTraceScope modelRequests(VcsSubsystem(eSubsystem::ModelRequests));
            synchronizeVcsCompiledScriptModels();
            for(int32_t model:environment.changedSpecialModels) {
                invalidateVcsMissionModel(model);
                for(const auto& character:environment.missionCharacters)
                    if(character.second.model==model)gMissionCharacterBlends.erase(character.first);
            }
            environment.changedSpecialModels.clear();
            std::set<int32_t> modelsToLoad = environment.requestedModels;
            modelsToLoad.insert(environment.empireRequestedModels.begin(),environment.empireRequestedModels.end());
            for(const auto& entity:environment.animatedEmpireEntities)if(entity.model>=0)modelsToLoad.insert(entity.model);
            for(const auto& character:environment.missionCharacters)
                if(character.second.model>=0)modelsToLoad.insert(character.second.model);
            for(const auto& vehicle:environment.missionVehicles)
                if(!vehicle.second.deleted&&vehicle.second.model>=0)modelsToLoad.insert(vehicle.second.model);
            const auto requiredModels=modelsToLoad;
            for(const auto& object:environment.objects)
                if (object.model >= 0 && NativeModelTimeVisible(
                        NativeObjectTime(gDtzArchive.unpackedBytes(), object.model, gMissionVm.vcs),
                        gRuntime.clockHour))
                    modelsToLoad.insert(object.model);
            for (const auto& alias : environment.specialModelNames) {
                const int32_t model = alias.first;
                const auto previous = gLoadedSpecialModels.find(model);
                if (previous == gLoadedSpecialModels.end() || previous->second != alias.second) {
                    invalidateVcsMissionModel(model);
                    gLoadedSpecialModels[model] = alias.second;
                } else if (!gMissionCharacterAssets.count(model)) {
                    environment.residentModels.erase(model);
                }
                bool used = false;
                for (const auto& character : environment.missionCharacters) {
                    used |= character.second.model == model;
                }
                for (const auto& object : environment.objects) {
                    used |= object.model == model;
                }
                for(const auto& entity:environment.animatedEmpireEntities)used|=entity.model==model;
                if (!used && !environment.requestedModels.count(model) &&
                    !environment.empireRequestedModels.count(model) && !environment.specialModelOwners.count(model)) {
                    if (gMissionCharacterAssets.count(model)) {
                        invalidateVcsMissionModel(model);
                    }
                } else if (used) {
                    modelsToLoad.insert(model);
                }
            }
            if (environment.residentPlayerModel) {
                const int32_t model = environment.residentPlayerModel();
                if (VcsLivePlayerModel(environment, model) &&
                    !VcsNeedsSeparateModelAsset(environment, model))
                    modelsToLoad.erase(model);
            }
            std::string modelAnimationError;
            if (!PreparePedModelAnimations(gDtzArchive, modelsToLoad, environment.residentModels,
                gPlayerAnimation, gPedestrianAnimation, modelAnimationError)) {
                gMissionVm.recordRuntimeFault(modelAnimationError);
                gStatus = gMissionVm.diagnostic;
                setStatus(widen(gStatus));
                InvalidateRect(hwnd, nullptr, FALSE);
                return false;
            }
            for (int32_t model : modelsToLoad) {
                if (model < 0 || environment.residentModels.count(model)) {
                    continue;
                }
                if (!environment.specialModelNames.count(model) &&
                    DecodeVehicleDefinition(gDtzArchive.unpackedBytes(),uint32_t(model),gMissionVm.vcs).domain!=eVehicleDomain::Unknown &&
                    ensureVcsPlayTestVehicleModel(uint32_t(model))) {
                    environment.residentModels.insert(model);
                    continue;
                }
                if (gMissionCharacterAssets.count(model)) {
                    environment.residentModels.insert(model);
                    continue;
                }
                std::string name;
                std::string error;
                std::vector<CGameModel> assets;
                if (MissionModelAssetName(model, name) &&
                    LoadWindowsGameplayModels(gDtzArchive, {name}, assets, error) && !assets.empty()) {
                    gMissionCharacterAssets.emplace(model, std::move(assets.front()));
                    environment.residentModels.insert(model);
                } else if(ensureVcsCompiledScriptModel(uint32_t(model),error)) {
                    environment.residentModels.insert(model);
                } else if(!requiredModels.count(model)&&
                    !environment.specialModelNames.count(model)&&NativeModelAvailable(gDtzArchive,model)) {
                    // # Native0092 permits a valid collision/blip anchor with no RW object.
                    continue;
                } else {
                    if (error.empty()) error = name.empty() ?
                        "No readable native model directory entry or world geometry." :
                        "Model geometry or texture decoding failed.";
                    const std::string label = name.empty() ? std::string{} : " (" + name + ")";
                    gMissionVm.recordRuntimeFault("Requested model " + std::to_string(model) +
                        label + " could not be read: " + error);
                    gStatus = gMissionVm.diagnostic;
                    setStatus(widen(gStatus));
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return false;
                }
            }
            modelRequests.finish();
            UpdateAnimatedEmpireEntities(environment,
                gCamera.initialized?gCamera.eye.x:gPlayerWorldX,
                gCamera.initialized?gCamera.eye.y:gPlayerWorldY);
            for (const auto& bank : environment.requestedAnimationBanks) {
                std::string error;
                if (!gPlayerAnimation.loadAnimationBank(gDtzArchive, bank, error) ||
                    !gPedestrianAnimation.loadAnimationBank(gDtzArchive, bank, error)) {
                    gMissionVm.state = eMissionState::Unsupported;
                    gMissionVm.diagnostic = "Requested animation bank " + bank + ": " + error;
                    break;
                }
            }
            for(const auto group:environment.requestedAnimationGroups) {
                std::string error;
                if(!gPlayerAnimation.loadAnimationGroup(gDtzArchive,group,error)||
                    !gPedestrianAnimation.loadAnimationGroup(gDtzArchive,group,error)) {
                    gMissionVm.state=eMissionState::Unsupported;
                    gMissionVm.diagnostic="Requested animation group "+std::to_string(group)+": "+error;
                    break;
                }
            }
            for(const auto& bank:environment.animationBanks) {
                std::string error;
                if(!environment.setAnimationBankLoaded(bank,true,error)) {
                    gMissionVm.state=eMissionState::Unsupported;
                    gMissionVm.diagnostic="Could not load animation file "+bank+": "+error;break;
                }
            }
            std::string weaponCommandError;
            if(!ApplyMissionWeapons(gRuntime,environment,weaponCommandError,gMissionVm.vcs)) {
                gMissionVm.state=eMissionState::Unsupported;
                gMissionVm.diagnostic=weaponCommandError;
            }
            if(environment.radioChanged) {
                gRuntime.radioEnabled=environment.radioEnabled;
                environment.radioChanged=false;
            }
            gStoriesSky.setExtraColours(environment.extraColor,environment.extraColorFade);
            {
                environment.weatherChanged=false;
                environment.weatherRestoreRequested=false;
            }
            if (environment.weatherRestoreRequested) {
                const auto& weather = environment.weatherState;
                gStoriesSky.setNativeWeatherState(unsigned(weather.previous), unsigned(weather.current),
                    weather.interpolation, weather.rain);
                environment.weatherRestoreRequested = false;
            }
            const bool scriptChaseCamera=environment.camera.active&&environment.cameraFocus.kind==3&&
                environment.cameraFocus.mode==3;
            if(environment.cameraBehindPlayerRequested&&!scriptChaseCamera) {
                gCameraRefocusRequested=true;
                environment.cameraBehindPlayerRequested=false;
            }
            if(environment.cameraFrontPlayerRequested&&!scriptChaseCamera) {
                ResetStoriesCamera(gCamera,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading+180.0f);
                gCameraRefocusRequested=false;environment.cameraFrontPlayerRequested=false;
            }
            UpdateLevelSplash(gRuntime,environment);
            UpdateCarGenerators(gRuntime,environment,gDtzArchive.nativeWorld(),
                gNativeVehicles,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gMissionVm.vcs,
                VcsCameraFieldOfView(environment.camera.active?environment.camera.fieldOfView:
                    gCamera.manualAimActive||gCamera.aimLocked||gCamera.idle.controller.active?
                        gCamera.fieldOfView:70.0f,
                    environment.camera.vcsFieldOfViewOverride),
                [](uint32_t model){return ensureVcsPlayTestVehicleModel(model);},
                [](size_t removed) {
                    const auto remap=[removed](int32_t& index) {
                        if(index==int32_t(removed))index=-1;
                        else if(index>int32_t(removed)&&index!=INT32_MAX)--index;
                    };
                    remap(gRadioVehicle);
                    remap(gRadioOccupiedVehicle);
                    std::map<size_t,CAnimationTransition> transitions;
                    for (auto& entry : gVehicleDriverTransitions) {
                        if (entry.first == removed) continue;
                        const size_t slot = entry.first > removed ? entry.first - 1 : entry.first;
                        transitions.emplace(slot,std::move(entry.second));
                    }
                    gVehicleDriverTransitions.swap(transitions);
                    for(auto& voice:gEngines) {
                        if(voice.vehicle==int32_t(removed))for(auto& player:voice.players) {
                            if(player)player->cancelled=true;
                            player.reset();
                        }
                        remap(voice.vehicle);
                    }
                });
            // # Bind SCM-created cars to actual traffic actors, so script coordinates and alive/dead queries refer to the rendered car.
            for(auto& entry:environment.missionVehicles) {
                const int32_t handle=entry.first;
                auto& scripted=entry.second;
                // # Slots can move when other actors are removed or restored. The script handle remains the identity of the live vehicle.
                if(!scripted.deleted&&(scripted.spawnedSlot<0||
                    size_t(scripted.spawnedSlot)>=gNativeVehicles.size()||
                    size_t(scripted.spawnedSlot)>=gRuntime.vehicles.size()||
                    gRuntime.vehicles[size_t(scripted.spawnedSlot)].scriptHandle!=handle)) {
                    scripted.spawnedSlot=-1;
                    for(size_t slot=0;slot<std::min(gNativeVehicles.size(),gRuntime.vehicles.size());++slot)
                        if(gRuntime.vehicles[slot].scriptHandle==handle) {
                            scripted.spawnedSlot=int32_t(slot);break;
                        }
                }
                if(scripted.spawnedSlot>=0&&size_t(scripted.spawnedSlot)<gRuntime.vehicles.size()&&
                    gRuntime.vehicles[size_t(scripted.spawnedSlot)].scriptHandle==handle) {
                    const size_t slot=size_t(scripted.spawnedSlot);
                    gRuntime.vehicles[slot].canBeDamaged=scripted.canBeDamaged;
                    gRuntime.vehicles[slot].onlyDamagedByPlayer=scripted.onlyDamagedByPlayer;
                    if(scripted.extinguishFireRequested&&!scripted.deleted)
                        ExtinguishGameVehicle(gRuntime,slot);
                    scripted.extinguishFireRequested=false;
                }
                if(scripted.deleted) {
                    const size_t previousCars=gNativeVehicles.size();
                    RemoveMissionVehicle(gRuntime,gNativeVehicles,environment,handle);
                    refreshVcsClearedActorPresentation(previousCars,gNativePedestrians.size());
                    continue;
                }
                if(scripted.spawnedSlot>=0) {
                    const size_t slot=size_t(scripted.spawnedSlot);
                    if(slot<gNativeVehicles.size()&&slot<gRuntime.vehicles.size()&&
                        gRuntime.vehicles[slot].scriptHandle==handle) {
                        auto& actor=gNativeVehicles[slot];
                        auto& vehicle=gRuntime.vehicles[slot];
                        ApplyMissionVehicleOverrides(vehicle, actor, environment, handle);
                        if(scripted.healthChangedByScript) {
                            vehicle.health=scripted.health;
                            scripted.healthChangedByScript=false;
                        }
                        if(scripted.primaryColor>=0)vehicle.primaryColor=scripted.primaryColor;
                        vehicle.damageProofs=scripted.damageProofs;
                        vehicle.heavy=scripted.heavy;
                        vehicle.mass=vehicle.nativeDefinition.mass*vehicle.massMultiplier*(vehicle.heavy?3.0f:1.0f);
                        if(scripted.secondaryColor>=0)vehicle.secondaryColor=scripted.secondaryColor;
                        vehicle.positionFrozen=scripted.positionFrozen;
                        vehicle.collisionEnabled=scripted.collisionEnabled;
                        vehicle.loadCollision=scripted.loadCollision;
                        vehicle.onlyDamagedByPlayer=scripted.onlyDamagedByPlayer;
                        vehicle.canBeDamaged=scripted.canBeDamaged;vehicle.visible=scripted.visible;
                        vehicle.siren=scripted.siren;vehicle.doorLock=scripted.doorLock;vehicle.wrecked=scripted.wrecked;
                        if(scripted.extinguishRequested) {vehicle.burning=false;vehicle.engineFireSpent=true;scripted.extinguishRequested=false;}
                        vehicle.renderAlpha=scripted.renderAlpha;
                        ApplyMissionVehicleTransform(vehicle,actor,scripted,environment);
                        scripted.headingChangedByScript=scripted.velocityChangedByScript=false;
                        if(scripted.scriptStatus>=0) {
                            vehicle.parked=scripted.scriptStatus==4||scripted.scriptStatus==5;
                            if(scripted.scriptStatus==5)vehicle.health=0;
                            if(vehicle.parked)vehicle.hasDriver=false;
                        }
                        if(scripted.driver>=0)vehicle.hasDriver=scripted.aiActive;
                        scripted.movedByScript=false;
                        scripted.x=actor.position.x;scripted.y=actor.position.y;
                        scripted.z=actor.position.z;
                        scripted.heading=actor.yaw-90.0f;
                        scripted.health=vehicle.health;
                        scripted.alive=vehicle.health>0.0f;
                        continue;
                    }
                    scripted.spawnedSlot=-1;
                }
                const float dx=scripted.x-gPlayerWorldX,dy=scripted.y-gPlayerWorldY;
                const bool aircraft = scripted.aiMission == 20 || scripted.aiMission == 22 ||
                    (scripted.model >= 0 && VehicleDomain(gDtzArchive.unpackedBytes(),
                        uint32_t(scripted.model), gMissionVm.vcs) == eVehicleDomain::Air);
                const float streamDistance = aircraft ? 500.0f : 120.0f;
                const bool introConvoy=environment.introMissionProtected&&
                    scripted.alive&&!scripted.deleted&&
                    (scripted.drivingToTarget||scripted.aiActive);
                if(!introConvoy&&
                    (environment.remoteVehicle)!=handle&&(dx*dx+dy*dy>streamDistance*streamDistance||
                    std::fabs(scripted.z-gPlayerWorldZ)>(aircraft?500.0f:32.0f)))continue;
                std::string constructionError;
                if(!constructVcsMissionVehicle(handle,constructionError)) {
                    gStatus=constructionError;
                    continue;
                }
            }
            // # CLEAR_AREA removes disposable actors without generating deaths or explosions.
            for(const auto& clear:environment.clearAreaEvents) {
                const auto inside=[&](const CVector& position) {
                    const float dx=position.x-clear.x,dy=position.y-clear.y;
                    const float dz=position.z-clear.z;
                    return dx*dx+dy*dy+dz*dz<=clear.radius*clear.radius;
                };
                const size_t previousCars=gNativeVehicles.size(),previousPedestrians=gNativePedestrians.size();
                ClearMissionRadius(gRuntime,gNativeVehicles,gNativePedestrians,
                    environment,{clear.x,clear.y,clear.z},clear.radius);
                refreshVcsClearedActorPresentation(previousCars,previousPedestrians);
                if(clear.particles) {
                    auto& particles=gRuntime.particles;
                    particles.erase(std::remove_if(particles.begin(),particles.end(),
                        [&](const auto& item){return inside(item.position);}),particles.end());
                }
            }
            environment.clearAreaEvents.clear();
            updateVcsScmCutscene(frameElapsedSeconds);
            if(environment.playerWarped) {
                int32_t slot=-1;
                if(environment.inVehicle) {
                    const auto vehicle=environment.missionVehicles.find(environment.occupiedMissionVehicle);
                    if(vehicle!=environment.missionVehicles.end())slot=vehicle->second.spawnedSlot;
                }
                if(!environment.inVehicle||(slot>=0&&size_t(slot)<gRuntime.vehicles.size())) {
                    gRuntime.occupiedVehicle=slot;gRuntime.transitionVehicle=-1;
                    gRuntime.playerVehicleSeat=slot>=0?environment.playerPassengerSeat:-1;
                    gRuntime.vehicleAction=CGame::VehicleAction::None;
                    gRuntime.playerReaction.reset();gRuntime.vehicleExitPose={};
                    gRuntime.playerFall={};gRuntime.landingTime=0;
                    gRuntime.playerVehicleContact={};gRuntime.playerBulletReaction={};
                    gRuntime.statisticsPositionValid=false;
                    gRuntime.pedestrianContactPlayerVelocity={};
                    if(slot>=0) {
                        auto& vehicle=gRuntime.vehicles[size_t(slot)];
                        if(gRuntime.playerVehicleSeat<0) {vehicle.hasDriver=false;vehicle.parked=false;}
                    }
                    environment.playerWarped=false;
                }
            }
            gPlayerWorldX=environment.x;gPlayerWorldY=environment.y;gPlayerWorldZ=environment.z;
            gPlayerHeading=environment.heading+90.0f;
            if(gRuntime.cheats.unlimitedHealth&&gRuntime.health>0&&
                environment.health<gRuntime.health)environment.health=gRuntime.health;
            gRuntime.health=environment.health;
            gRuntime.armour=environment.armour;
            ApplyMissionClock(gRuntime,environment);
            gRuntime.money=environment.money;gRuntime.wanted=environment.wanted;
            gRuntime.maxWanted=environment.maxWanted;
            gRuntime.policeIgnorePlayer=environment.policeIgnorePlayer;
            gRuntime.wantedMultiplier=environment.wantedMultiplier;
            gRuntime.playerControl=environment.control&&!environment.resprayControlsHeld()&&(!environment.playerPositionFrozen||
                (VcsRemoteVehicleSlot(gRuntime)>=0));
            gRuntime.visibleArea=environment.area;
            for(auto& pickup:environment.pickups) {
                if(pickup.removed||pickup.z>-100||std::hypot(pickup.x-environment.x,pickup.y-environment.y)>140)continue;
                const float fraction=TraceNativeSegment(gDtzArchive.nativeWorld(),
                    {pickup.x,pickup.y,1000},{pickup.x,pickup.y,-1000});
                if(fraction<1)pickup.z=1000-fraction*2000+0.5f;
            }
            UpdateMissionPickups(environment,gRuntime,MissionModelName,gMissionVm.vcs,
                VcsWardrobe::shirtHandle(gMissionProgram.persistentSaveGlobals(),gDtzArchive.isPsp()));
            if(environment.inVehicle&&size_t(gRuntime.occupiedVehicle)<gNativeVehicles.size()) {
                auto& vehicle=gNativeVehicles[size_t(gRuntime.occupiedVehicle)];
                float waterHeight=environment.z;
                if(vehicle.water&&!NativeWaterHeight(gDtzArchive.nativeWorld(),environment.x,environment.y,waterHeight)) {
                    gRuntime.occupiedVehicle=-1;
                } else {
                    vehicle.position={environment.x,environment.y,vehicle.water?waterHeight:environment.z};
                    vehicle.yaw=environment.heading+90.0f;
                }
            }
            const auto translatedText=[&](const std::string& key,const std::vector<int32_t>& numbers,
                const std::string& stringKey=std::string{}) {
                const auto units=MissionFormattedText(environment,key,numbers,stringKey);
                return narrow(std::wstring(units.begin(),units.end()));
            };
            {
            gRuntime.missionText=environment.messageMilliseconds?
                translatedText(environment.messageKey,environment.messageNumbers,environment.messageStringKey):std::string{};
            }
            uint64_t newestAudioSubtitle=0;
            for(const auto& slot:environment.audioSlots)if(environment.missionAudioSubtitleEnabled&&slot.playbackStarted&&!slot.finished&&
                !slot.subtitleKey.empty()&&slot.serial>newestAudioSubtitle) {
                std::u16string units;
                if(gMissionGxt.lookup(slot.subtitleKey,environment.missionText,units)) {
                    newestAudioSubtitle=slot.serial;
                    gRuntime.missionText=narrow(std::wstring(units.begin(),units.end()));
                }
            }
            if(environment.cutscene.playing&&environment.missionAudioSubtitleEnabled) {
                std::u16string units;
                if(!environment.cutscene.subtitleKey.empty()&&
                    gMissionGxt.lookup(environment.cutscene.subtitleKey,environment.missionText,units))
                    gRuntime.missionText=narrow(std::wstring(units.begin(),units.end()));
                else if(!environment.cutscene.subtitleText.empty()||newestAudioSubtitle==0)
                    gRuntime.missionText=environment.cutscene.subtitleText;
            }
            gRuntime.missionHelp=translatedText(environment.helpMessage,environment.helpMessageNumbers);
        }
        {
            auto& environment=gMissionEnvironment;
            const bool displaySuppressed=environment.widescreen||environment.cutscene.playing||gCutsceneActive||
                !gRuntime.hud||!environment.wantsHud;
            if(!gDebugMenuOpen&&!gRuntime.pauseMenu&&!gRuntime.paused) {
                const auto pager=UpdateMissionPager(environment,displaySuppressed);
                gRuntime.pagerText=narrow(std::wstring(pager.begin(),pager.end()));
            }
        }
        simulationTimer.switchTo(gSimulationStages.population);
        if(!gRuntime.paused) gAnimationTime += seconds;
        if(gRuntime.livePaths.nodes.empty())gRuntime.livePaths=gDtzArchive.nativeWorld().paths;
        gRuntime.appliedRoadChanges=ApplyNativeRoadChanges(gRuntime.livePaths,
            gMissionEnvironment.roadChanges,gRuntime.appliedRoadChanges);
        const auto& paths = gRuntime.livePaths;
        if(!gRuntime.paused&&!gRuntime.pauseMenu&&!gDebugMenuOpen) {
            const auto& environment=gMissionEnvironment;
            UpdateEscalators(gRuntime.escalators,gDtzArchive.nativeWorld(),gCamera.eye,
                environment.gameMilliseconds,EscalatorFreeObjectSlots(gRuntime.escalators,
                    environment.objects.size()),bool(gEscalatorStepAsset),
                [&](const CVector& point,float radius) {
                    return !environment.sphereOnScreen||environment.sphereOnScreen({point.x,point.y,point.z},radius);
                });
            if(!environment.cutscene.playing&&!gCutsceneActive) {
                CVector player{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
                CarryEscalatorActors(gRuntime,gDtzArchive.nativeWorld(),gNativePedestrians,player);
                gPlayerWorldX=player.x;gPlayerWorldY=player.y;gPlayerWorldZ=player.z;
            }
        }
        if (!gDebugMenuOpen && !gCutsceneActive&&!gOpeningMovies.active()) {
            const auto populationStarts=PedTravelStarts(gNativePedestrians,gRuntime.pedestrians);
            {
                if(!gRuntime.paused&&!gRuntime.pauseMenu&&gMissionEnvironment.streamingEnabled&&
                    gMissionEnvironment.pedDensityMultiplier>0) {
                    const auto population=NativePopulationAt(gMissionEnvironment,
                        {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gRuntime.clockHour);
                    auto populationModels=PopulationPedestrianModels(gMissionEnvironment,
                        population,gRuntime.pedestrianGroups,false);
                    if(gRuntime.elapsed>=gRuntime.nextNearbyPopulationModelSearch) {
                        gRuntime.nextNearbyPopulationModelSearch=gRuntime.elapsed+.25f;
                        const CVector position{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
                        const auto candidates=CreateNativeTraffic(paths,position,false,
                            gRuntime.pedestrians.size(),40.0f,100.0f);
                        for(const auto& candidate:candidates) {
                            const auto local=NativePopulationAt(gMissionEnvironment,
                                candidate.position,gRuntime.clockHour);
                            if(!local.available||local.values.pedestrians[0]<=0)continue;
                            AppendPopulationPedestrianModels(populationModels,gMissionEnvironment,
                                local,gRuntime.pedestrianGroups,false);
                        }
                    }
                    if(gRuntime.extendedAndSaFeatures&&
                        gRuntime.extendedGangSlotAt) {
                        const CVector player{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
                        for(int32_t slot=0;slot<9;++slot) {
                            const int32_t owner=gRuntime.extendedGangSlotAt(player,slot);
                            if(owner==slot||owner<0||owner>=9)continue;
                            for(int32_t model:gMissionEnvironment.gangs[size_t(owner)].pedModels)
                                if(model>0&&std::find(populationModels.begin(),populationModels.end(),
                                    uint32_t(model))==populationModels.end())populationModels.push_back(uint32_t(model));
                        }
                    }
                    for(uint32_t model:populationModels) {
                            if(std::any_of(gPedestrianAssets.begin(),gPedestrianAssets.end(),
                                [&](const auto& asset){return asset.pedStats.valid&&asset.pedStats.modelId==model;})||
                                !gRuntime.populationModelsAttempted.insert(model).second)continue;
                            const auto name=MissionModelName(int32_t(model));
                            std::string error;std::vector<CGameModel> decoded;
                            if(!name.empty()&&LoadWindowsGameplayModels(gDtzArchive,{name},decoded,error))
                                for(auto& asset:decoded)if(asset.pedStats.valid&&asset.pedStats.modelId==model) {
                                    if(!PreparePedModelAnimations(gDtzArchive,{int32_t(model)},{},
                                        gPlayerAnimation,gPedestrianAnimation,error)) {
                                        gMissionVm.state=eMissionState::Unsupported;
                                        gMissionVm.diagnostic=error;gStatus=error;
                                        gActive=false;gPlayerCameraEnabled=false;
                                        setStatus(widen(gStatus));return false;
                                    }
                                    std::vector<CModelPoint> pose;
                                    if(gPedestrianAnimation.sample(asset.model,ePedMotion::Walk,0,pose,error))
                                        gPedestrianAssets.push_back(std::move(asset));
                                }
                            break; // Decode at most one additional ambient model in a frame.
                        }
                }
                if(gRuntime.pedestrianModelStats.size()!=gPedestrianAssets.size()) {
                    gRuntime.pedestrianModelStats.clear();
                    gRuntime.pedestrianModelRoles.clear();
                    for(const auto& asset:gPedestrianAssets) {
                        gRuntime.pedestrianModelStats.push_back(asset.pedStats);
                        gRuntime.pedestrianModelRoles.push_back(ServicePedestrianRole(asset.name,gMissionVm.vcs,asset.pedStats));
                    }
                }
                gPedestrianBlends.resize(gRuntime.pedestrians.size());
                gPedShotSeen.resize(gRuntime.pedestrians.size());
                RefreshPedestrians(gRuntime,paths,gDtzArchive.nativeWorld(),gNativePedestrians,
                    {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerCameraYaw,gNativeVehicles);
                gPedestrianBlends.resize(gNativePedestrians.size());
                gPedShotSeen.resize(gNativePedestrians.size());
                for(size_t index=0;index<gNativePedestrians.size()&&index<gRuntime.pedestrians.size();++index) {
                    const auto& ped=gRuntime.pedestrians[index];
                    const auto& position=gNativePedestrians[index].position;
                    if(index<populationStarts.size()&&populationStarts[index].matches(ped)) {
                        const auto& previous=populationStarts[index].position;
                        if(position.x==previous.x&&position.y==previous.y&&position.z==previous.z)continue;
                    }
                    gPedestrianBlends[index]={};
                    gPedShotSeen[index]=ped.shotSerial;
                }
            }
            gPedestrianBlends.resize(gNativePedestrians.size());
            gPedShotSeen.resize(gNativePedestrians.size());
            simulationTimer.switchTo(gSimulationStages.garages);
            std::string garageError;
            if(!AdvanceVcsSafehouseGarages(gRuntime,gNativeVehicles,seconds,garageError)) {
                gMissionVm.state=eMissionState::Unsupported;
                gMissionVm.diagnostic=garageError;
            }
            simulationTimer.switchTo(gSimulationStages.traffic);
            trafficStarts=PedTravelStarts(gNativePedestrians,gRuntime.pedestrians);
            UpdateGameTraffic(gRuntime,paths,gNativePedestrians,gNativeVehicles,
                {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},seconds,&gDtzArchive.nativeWorld());
            if(!gRuntime.paused&&!gRuntime.pauseMenu)
            if(!gRuntime.vehiclePhysicsError.empty()) {
                gMissionVm.state=eMissionState::Unsupported;
                gMissionVm.diagnostic=gRuntime.vehiclePhysicsError;
                gStatus=gRuntime.vehiclePhysicsError;
                gActive=false;gPlayerCameraEnabled=false;
                setStatus(widen(gStatus));
                return false;
            }
            if(gRuntime.health<=0)gPlayerMotion=ePedMotion::Dead;
            if (seconds>0.0f) {
                gPedestrianBlends.resize(gNativePedestrians.size());
                gPedShotSeen.resize(gNativePedestrians.size());
                for(size_t index=0;index<gNativePedestrians.size()&&index<gRuntime.pedestrians.size();++index) {
                    auto& blend=gPedestrianBlends[index];
                    if(index>=trafficStarts.size()||!trafficStarts[index].matches(gRuntime.pedestrians[index])) {
                        blend={};
                        gPedShotSeen[index]=gRuntime.pedestrians[index].shotSerial;
                        continue;
                    }
                    std::string error;
                    if(!AdvanceAmbientTravel(gPedestrianAnimation,
                        gRuntime,gNativePedestrians[index],index,paths.vcs,seconds,
                        trafficStarts[index],blend,error))gAnimationStatus=error;
                }
            }
        }
        simulationTimer.switchTo(gSimulationStages.audio);
        updateVcsPlayTestRadio(seconds);
        gMissionEnvironment.hour=gRuntime.clockHour;
        gStoriesSky.setTime(gRuntime.clockHour);
    } else {
        simulationTimer.switchTo(gSimulationStages.audio);
        updateVcsPlayTestRadio(0);
    }
    return true;
}
