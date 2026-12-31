// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/platform/windows/SaveMenu.h"
#include "src/text/GXTPlainText.h"
#include "src/control/MissionTitles.h"
#include "src/frontend/Wardrobe.h"
#include "src/core/UserDirectories.h"
#include "src/control/ArmyTolerance.h"
#include "GameSavePolicy.h"
#include "SaveWeaponTable.h"

static std::string MissionModelName(int32_t model) {
    const auto special=gMissionEnvironment.specialModelNames.find(model);
    if(special!=gMissionEnvironment.specialModelNames.end())return special->second;
    if(model<0)return gGameScm.scriptObjectName(model);
    size_t index=0;std::string name;
    gDtzArchive.findModelDirEntryByModelId(uint32_t(model),index,name);return name;
}
static bool gSaveSlotsOpen=false;
static std::string gSaveStatus;
static std::filesystem::path gPendingSaveFile;
static bool QueueGameStart(int slot);
static void ResetFrontendKeyboard();
static bool CanSaveGame() {
    const auto& e=gMissionEnvironment;
    const int flag=e.declaredMissionFlag;
    const bool mission=flag>=0&&size_t(flag)<gMissionVm.globals.size()&&gMissionVm.globals[size_t(flag)]!=0;
    const bool liveMission=gMissionVm.isMissionThread&&(gMissionVm.state==eMissionState::Running||gMissionVm.state==eMissionState::Waiting);
    return !e.mobilePhones.count(0)&&!liveMission&&gActive&&gGameMode&&gMissionProgram.active()&&(!mission||!e.saveGameFinished)&&
        !e.cutscene.loaded&&!e.cutscene.playing&&e.undressedCharacters.empty()&&gRuntime.health>0&&gRuntime.wanted==0&&
        gRuntime.occupiedVehicle<0&&gRuntime.entryTransition<0&&
        !gRuntime.playerJetSkiFallActive&&!gRuntime.playerReaction.scriptedDive()&&!gRuntime.playerReaction.holding()&&
        gRuntime.vehicleAction==CGame::VehicleAction::None;
}
static std::filesystem::path DocumentsDirectory() {
    PWSTR documents=nullptr;
    const HRESULT result=SHGetKnownFolderPath(FOLDERID_Documents,KF_FLAG_CREATE,nullptr,&documents);
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(documents,&CoTaskMemFree);
    if(FAILED(result)||!documents)return {};
    return std::filesystem::path(documents);
}
static std::filesystem::path OldUserFilesDirectory(bool vcs) {
    return PreviousGameUserDirectory(DocumentsDirectory());
}
static std::filesystem::path UserFilesDirectory(bool vcs) {
    const auto directory=GameUserDirectory(DocumentsDirectory());
    if(directory.empty())return {};
    std::error_code error;
    std::filesystem::create_directories(directory,error);
    if(error)return {};
    return directory;
}
static std::filesystem::path SaveSlotPath(int slot) {
    if(slot<1||slot>8)return {};
    const auto directory=UserFilesDirectory(gMissionVm.vcs);
    if(directory.empty())return {};
    return SaveFilePath(directory, slot);
}
static std::filesystem::path PreviousSaveSlotPath(int slot) {
    return SaveFilePath(OldUserFilesDirectory(gMissionVm.vcs), slot);
}
static std::filesystem::path LegacySaveSlotPath(int slot) {
    wchar_t directory[MAX_PATH]{};
    const auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",directory,MAX_PATH);
    if(!length||length>=MAX_PATH)return {};
    return std::filesystem::path(directory)/L"reVCS"/L"Saves"/
        (std::wstring(L"VCS-")+std::to_wstring(slot)+L".slsav");
}
static std::vector<std::filesystem::path> SaveSlotFiles(int slot) {
    std::vector<std::filesystem::path> files;
    if (slot < 1 || slot > 8) return files;
    for (const auto& path : {SaveSlotPath(slot), PreviousSaveSlotPath(slot), LegacySaveSlotPath(slot)}) {
        std::error_code error;
        if (!path.empty() && std::filesystem::is_regular_file(path, error))
            files.push_back(path);
    }
    return files;
}

static bool HasSaveSlot(int slot) {
    return !SaveSlotFiles(slot).empty();
}

[[maybe_unused]] static bool HasSavedGame(bool) {
    for (int slot = 1; slot <= 8; ++slot)
        if (HasSaveSlot(slot)) return true;
    return false;
}

static bool DeleteSaveSlot(int slot, std::string& error) {
    error.clear();
    auto files = SaveSlotFiles(slot);
    if (files.empty()) {
        error = "No Save Game Data";
        return false;
    }
    // # Leave the newest save in place if an older copy cannot be removed.
    for (auto file = files.rbegin(); file != files.rend(); ++file) {
        std::error_code failure;
        if (!std::filesystem::remove(*file, failure)) {
            error = "The saved game could not be deleted.";
            return false;
        }
    }
    return true;
}

static bool GameSaveSlot(int slot, bool load, const std::filesystem::path& pcPath = {}) {
    gSaveStatus.clear();
    auto path = load ? pcPath : SaveSlotPath(slot);
    if (load && path.empty()) {
        const auto files = SaveSlotFiles(slot);
        if (files.empty()) {
            gSaveStatus = "No Save Game Data";
            return false;
        }
        path = files.front();
    }
    if(path.empty()){gSaveStatus="Cannot locate your save folder.";return false;}
    try {
        revcs_save::State state;
        if(!load) {
            if(gRuntime.playerReaction.scriptedDive()||gRuntime.playerReaction.holding()) {
                gSaveStatus="Wait until the character finishes the current action before saving.";return false;
            }
            if(!CanSaveGame()){gSaveStatus="Save in free roam, on foot, outside missions and without a wanted level.";return false;}
            UpdateAdrenaline(gRuntime);
            UpdateKillFrenzy(gRuntime);
            ReconcileSafehouseGarageMode(gRuntime,gNativeVehicles);
            state.environment=gMissionEnvironment;state.mission=gMissionVm;state.program=gMissionProgram;
            if(!CaptureMissionCrouches(gRuntime,state.environment)) {
                gSaveStatus="Stand up before saving. The current crouch animation cannot be saved.";return false;
            }
            state.environment.statistics=gRuntime.statistics;
            auto& e=state.environment;e.x=gPlayerWorldX;e.y=gPlayerWorldY;e.z=gPlayerWorldZ;
            e.heading=gPlayerHeading-90;e.health=gRuntime.health;e.armour=gRuntime.armour;
            e.hour=gRuntime.clockHour;
            PrepareSavedGame(e);
            e.money=gRuntime.money;e.wanted=gRuntime.wanted;
            e.saveMenuRequested=false;e.saveGameFinished=true;
            UpdateBetaWeaponGrants(gRuntime);
            state.betaWeapons=gRuntime.betaWeapons;
            state.adrenaline=gRuntime.adrenaline;
            state.killFrenzy=gRuntime.killFrenzy;
            state.restartTaxi=gRuntime.restartTaxi;
            state.populationRandom=gRuntime.populationRandom;
            state.generatorStates=gRuntime.generatorStates;
            state.betaVehicleBombsEnabled=gRuntime.betaVehicleBombsEnabled;
            state.inventory=gRuntime.inventory;state.confiscated=gRuntime.confiscatedWeapons;
            for(const auto& w:gRuntime.weapons)state.weaponIds.push_back(w.nativeId);
            for(const auto& pickup:gRuntime.pickups)if(!pickup.randomlyGenerated)state.dropped.push_back(pickup);
            state.equipped=gRuntime.persistentWeapon();
            if(gRuntime.usingRiderWeapon())CaptureMissionWeapons(gRuntime,state.environment);
            state.elapsed=gRuntime.elapsed;state.fortBaxterHeat=gRuntime.fortBaxterHeat;
            state.chimera=gRuntime.chimera;
            state.armyFatigues=gRuntime.armyFatigues;state.buyback=gRuntime.weaponBuybackAvailable;
            state.buybackPosition=gRuntime.weaponBuybackPosition;
            const auto parkedHandles=SafehouseParkingHandles(gRuntime,gNativeVehicles);
            for(size_t i=0;i<gNativeVehicles.size()&&i<gRuntime.vehicles.size();++i) {
                auto car=revcs_save::Vehicle::capture(gNativeVehicles[i],gRuntime.vehicles[i]);
                revcs_save::captureServiceCrew(car,gRuntime.vehicles[i],gRuntime);
                CaptureSafehouseOwnership(gRuntime,parkedHandles[i],car);
                state.vehicles.push_back(std::move(car));
            }
            std::filesystem::create_directories(path.parent_path());
            std::vector<uint8_t> gameBytes;
            if (!revcs_save::encode(state, gMissionVm, gameBytes, gSaveStatus))
                return false;
            std::vector<COutputFile> outputFiles{{path,&gameBytes}};
            if(!VcsWriteFilesTransaction(outputFiles,gSaveStatus))return false;
            gRuntime.statistics=state.environment.statistics;
            gMissionEnvironment.statistics=state.environment.statistics;
            revcsSetClock(gRuntime,state.environment.hour);
            gMissionEnvironment.hour=state.environment.hour;
            gMissionEnvironment.clockResetRequested=false;
            gMissionEnvironment.playerSprintEnergy=state.environment.playerSprintEnergy;
            gSaveStatus = "Game saved.";
        } else {
            if(!gGameMode||gMissionEnvironment.cutscene.loaded||gCutsceneActive) {
                gSaveStatus="Load from Game mode outside a cutscene.";return false;
            }
            if (!revcs_save::read(path, gMissionVm, state, gSaveStatus))
                return false;
            if(!ValidateVcsPedColorSetCursors(state.environment,state.mission.vcs,
                gDtzArchive.unpackedBytes(),gSaveStatus))return false;
            if(!revcs_save::restoreWeaponTable(state,gRuntime.weapons,gSaveStatus))return false;
            for(const auto& car:state.vehicles)if(!ensureVcsPlayTestVehicleModel(car.model)) {
                gSaveStatus="Cannot restore saved vehicle model "+std::to_string(car.model)+".";return false;
            }
            for(const auto& vehicle:state.vehicles) {
                const auto definition=std::find_if(gRuntime.modelDefinitions.begin(),
                    gRuntime.modelDefinitions.end(),
                    [&](const auto& item){return item.modelId==vehicle.model;});
                if(definition==gRuntime.modelDefinitions.end()||
                    !vehicle.validVcsPlaneControlsFor(*definition)||
                    !vehicle.validVcsJetSkiAxesFor(*definition)) {
                    gSaveStatus="Saved VCS vehicle controls do not match the loaded vehicle model.";
                    return false;
                }
                if(!vehicle.validComponentsFor(*definition)) {
                    gSaveStatus="Saved vehicle components do not match the loaded vehicle model.";
                    return false;
                }
            }
            CPedAnimations restoredPlayerAnimation;
            CPedAnimations restoredPedestrianAnimation;
            CGameModel restoredPlayer;
            {
                VcsWardrobe::repairDischargedCheckpoint(state,gDtzArchive.isPsp(),gExtendedAndSaFeatures);
                uint32_t model=0;
                const auto& name=state.environment.playerOutfit;
                if(!gDtzArchive.findModelIdByName(name,model)||model>INT32_MAX) {
                    gSaveStatus="The saved VCS outfit does not match a character model in the game files.";
                    return false;
                }
                if(!LoadGameCharacterSkin(gDtzArchive,int32_t(model),name,
                    restoredPlayer,gSaveStatus))return false;
            }
            if (!restoredPlayerAnimation.load(gDtzArchive, true, gSaveStatus) ||
                !restoredPedestrianAnimation.load(gDtzArchive, false, gSaveStatus)) {
                return false;
            }
            for (const auto& bank : state.environment.requestedAnimationBanks) {
                if (!restoredPlayerAnimation.loadAnimationBank(gDtzArchive, bank, gSaveStatus) ||
                    !restoredPedestrianAnimation.loadAnimationBank(gDtzArchive, bank, gSaveStatus)) {
                    return false;
                }
            }
            for (int32_t group : state.environment.requestedAnimationGroups) {
                if (!restoredPlayerAnimation.loadAnimationGroup(gDtzArchive, group, gSaveStatus) ||
                    !restoredPedestrianAnimation.loadAnimationGroup(gDtzArchive, group, gSaveStatus)) {
                    return false;
                }
            }
            std::unique_ptr<CLoadingScreen> loading;
            if (!gLoading) {
                loading = std::make_unique<CLoadingScreen>();
                loading->step(4, L"Restoring game");
            }
            // # Rebind to the destination before publishing, never to the temporary snapshot.
            if (!state.program.restoreBindings(gMissionVm,gMissionEnvironment)) {
                gSaveStatus="The saved scripts do not match the loaded game. Your current game is unchanged.";
                return false;
            }
            state.mission.environment=&gMissionEnvironment;
            state.environment.zones=&gDtzArchive.nativeWorld().zones;
            for(auto& entry:state.environment.missionVehicles)entry.second.spawnedSlot=-1;
            for(auto& generator:state.environment.carGenerators)generator.spawnedSlot=-1;
            stopVcsMissionPassedTune(false);
            // # The new scene may reuse the old vehicle slot with a different radio.
            closeVcsPlayTestRadio();
            gRadioWasDriving=false;
            gRadioOccupiedVehicle=-1;
            gRadioVehicle=-1;
            gScriptRadio=false;
            gRadioBroadcast={};
            resetVcsBuildingSwaps();
            gGameStart.loadGame();
            state.environment.dotMatrixLanguage = gMissionEnvironment.dotMatrixLanguage;
            state.environment.dotMatrixCatalogue = gMissionEnvironment.dotMatrixCatalogue;
            state.environment.particleCameraPosition = gMissionEnvironment.particleCameraPosition;
            // # A validated save replaces the world. Never clean old handles in the new scene.
            gMissionEnvironment=std::move(state.environment);
            gNativeCutscene.discard(gMissionEnvironment);
            gMissionEnvironment.frameScriptCheckpoints.clear();
            gMissionEnvironment.frameScriptShadows.clear();
            gMissionEnvironment.photographFlashUntil=0;
            if ((state.loadedVersion >= 22) || state.loadedVersion >= 83) {
                gMissionEnvironment.weatherRestoreRequested = true;
            }
            gMissionVm=std::move(state.mission);gMissionProgram=std::move(state.program);
            gPlayerAnimation = std::move(restoredPlayerAnimation);
            gPedestrianAnimation = std::move(restoredPedestrianAnimation);
            gRuntime.playerStats=restoredPlayer.pedStats;
            gPlayerModel=std::move(restoredPlayer.model);
            gPlayerImages=std::move(restoredPlayer.images);
            gPlayerTextureNames=std::move(restoredPlayer.textureNames);
            gPlayerName=std::move(restoredPlayer.name);
            gPlayerLoaded=true;
            gPlayerAnimation.configureCombatDefinitions(gRuntime.weapons,&gPlayerModel);
            ++gGraphicsRevision;
            gPlayerBlend = {};
            gPedestrianBlends = {};
            gMissionCharacterBlends.clear();
            gPlayerBlend.walkSpeed = gRuntime.walkSpeed;
            gPlayerBlend.runSpeed = gRuntime.runSpeed;
            for (auto& blend : gPedestrianBlends) {
                blend.walkSpeed = gRuntime.walkSpeed;
                blend.runSpeed = gRuntime.runSpeed;
            }
            auto& e=gMissionEnvironment;auto& r=gRuntime;
            r.statistics=e.statistics;r.statisticsPositionValid=false;
            r.riderWeapon={};
            r.inventory=std::move(state.inventory);r.confiscatedWeapons=std::move(state.confiscated);
            r.betaWeapons=state.betaWeapons;
            r.adrenaline=state.adrenaline;r.killFrenzy=state.killFrenzy;
            r.restartTaxi=state.restartTaxi;
            DisableEscalators(r.escalators,gDtzArchive.nativeWorld());
            r.populationRandom=state.populationRandom;
            r.generatorStates=std::move(state.generatorStates);
            if(state.loadedVersion<28) {
                const int32_t intro=FindIntroMissionSlot(gGameScm,gMissionVm.vcs);
                e.introMissionSlot=intro;
                e.introMissionProtected=intro>=0 && gMissionProgram.activeMission()>=0 &&
                    gMissionProgram.activeMission()<=intro &&
                    !(gMissionVm.missionSlot==intro &&
                      gMissionVm.missionOutcome==eMissionOutcome::Passed);
            }
            e.introMissionRestartQueued=false;
            r.playerRestart={};r.playerReaction.reset();r.playerDeath={};r.vehicleExitPose={};
            r.playerBulletReaction={};r.playerVehicleContact={};
            r.pedestrianContactPlayerVelocity={};r.nextVehiclePedContactIdentity=1;
            r.playerLastGunshotTime=-1000;r.playerLastGunshotPosition={};
            r.playerCorpseBlood={};r.bloodSplatSequence=0;r.roadSkids.clear();
            r.roadSkidTrails.clear();r.riderTrails.clear();r.riderLandingStrength=0;r.snowFootprints.clear();r.playerSnowFootsteps={};
            r.landingPrints.clear();
            r.tyreBloodContacts.clear();
            for(auto& entry:r.missionCombat) {
                entry.second.corpseBlood={};entry.second.bulletReaction={};entry.second.vehicleContact={};
            }
            r.equalizerScope=false;r.equalizerScopeHeld=false;
            r.pcGrabHeld=false;r.pcCancelAim=false;r.combatControlWeapon=-1;
            r.pcGrabCharge=false;r.pcGrabQuickStrike=false;r.pcGrabBodyStrike=false;
            r.playerFall={};
            r.playerJetSkiFall={};r.playerJetSkiFallActive=false;
            r.vehiclePhysicsError.clear();
            r.betaVehicleBombsEnabled=state.betaVehicleBombsEnabled;
            r.vehicleBombButtonWasDown=false;
            r.pickups=std::move(state.dropped);r.nextPickupRefresh=0;r.equippedWeapon=state.equipped;r.elapsed=state.elapsed;
            r.chimera=state.chimera;
            r.fortBaxterHeat=state.fortBaxterHeat;r.fortBaxterLastUpdate=r.elapsed;
            r.fortBaxterPendingDeaths=0;r.fortBaxterWasInScriptZone=false;
            r.fortBaxterScriptStateObserved=false;
            r.fortBaxterAlarm=CFortBaxterRetailResponse::alarmFromMissionHeat(r.fortBaxterHeat);
            r.armyFatigues=state.armyFatigues;
            r.weaponBuybackAvailable=state.buyback;r.weaponBuybackPosition=state.buybackPosition;
    r.health=e.health;r.armour=e.armour;r.money=e.money;r.wanted=e.wanted;
    r.moneyCounter={};r.moneyCounter.resetMoney(r.money);
            revcsSetClock(r,e.hour);e.clockResetRequested=false;
            r.visibleArea=e.area;r.playerControl=e.control;r.modelsKilledByPlayer=e.modelsKilledByPlayer;
            {
                const auto forModel=[&](int32_t model) {
                    const auto count=r.modelsKilledByPlayer.find(model);
                    return count==r.modelsKilledByPlayer.end()?uint32_t(0):count->second;
                };
                const uint64_t pending=uint64_t(forModel(97))+uint64_t(forModel(98));
                r.fortBaxterPendingDeaths=uint32_t(std::min<uint64_t>(pending,UINT32_MAX));
                const auto flags=e.characterFlags.find(0);
                if(flags!=e.characterFlags.end()) {
                    r.fortBaxterScriptStateObserved=true;
                    r.fortBaxterAlarm=CFortBaxterRetailResponse::hostileFromRetailScript(
                        e.gangs[3].attackWithPolice,flags->second);
                }
            }
            r.occupiedVehicle=-1;r.transitionVehicle=-1;r.vehicleAction=CGame::VehicleAction::None;
            r.entryTransition=-1;r.entryFade=0;r.entryNeedsLeave=false;r.verticalSpeed=0;
            r.ordinaryJumpApexZ.reset();
            ResetPlayerSprint(r);
            r.wastedActive=false;r.busted=false;r.playerDeathTime=0;r.respawnFade=0;r.crime={};r.crime.vcs=gMissionVm.vcs;
            r.targetedPed=-1;r.targetedDriverIdentity=0;r.shotTraces.clear();r.projectiles.clear();r.vcsSniperBullets={};r.waterCannons={};r.particles.clear();r.effects.clear();r.soundEvents.clear();
            r.sniperTraceActive=false;r.drunkMovementHistory={};
            r.playerLastShotTime=-1000.0f;r.playerMelee={};
            r.livePaths=gDtzArchive.nativeWorld().paths;r.appliedRoadChanges=0;
            gNativeVehicles.clear();gVehicleDriverTransitions.clear();r.nextVehicleRefresh=0;
            gNativePedestrians.clear();r.nextPedestrianRefresh=0;
            for(auto& ped:r.pedestrians)ped={};
            // # Ambient slots are reconstructed by the native zone/group generator after saved mission vehicles and actors are restored.
            r.fortBaxterPopulationAt=r.elapsed;r.policeDispatchTime=0;r.arrestProgress=0;
            r.vehicles.clear();
            // # Lowered the pool since we saved? We still need a slot for every car in the save.
            r.vehicles.resize(std::max(state.vehicles.size(),r.trafficCapacity()));
            for(const auto& saved:state.vehicles) {
                const auto definition=std::find_if(r.modelDefinitions.begin(),r.modelDefinitions.end(),
                    [&](const auto& model){return model.modelId==saved.model;});
                if(definition==r.modelDefinitions.end())continue; // Preloaded above.
                const size_t slot=gNativeVehicles.size();
                CVehicle vehicle;
                vehicle.model=size_t(definition-r.modelDefinitions.begin());
                ApplyVehicleDefinition(vehicle,*definition);
                if(vehicle.model<r.modelExtents.size()) {
                    vehicle.halfWidth=r.modelExtents[vehicle.model][0];vehicle.halfLength=r.modelExtents[vehicle.model][1];
                    vehicle.bodyHeight=r.modelExtents[vehicle.model][2];
                }
                saved.restore(vehicle);gNativeVehicles.push_back(saved.actor);r.vehicles[slot]=vehicle;
                if(saved.scriptHandle>=0)gMissionEnvironment.missionVehicles.at(saved.scriptHandle).spawnedSlot=int32_t(slot);
                for(auto& generator:gMissionEnvironment.carGenerators)
                    if(generator.handle==saved.generator)generator.spawnedSlot=int32_t(slot);
            }
            r.garageExtendedModeSeen.reset();
            ReconcileSafehouseGarageMode(r,gNativeVehicles);
            gPlayerWorldX=e.x;gPlayerWorldY=e.y;gPlayerWorldZ=e.z;gPlayerHeading=e.heading+90;
            r.playerPosition={e.x,e.y,e.z};
            ResetStoriesCamera(gCamera,r.playerPosition,gPlayerHeading);
            gCameraRefocusRequested=true;
            gMissionCharacterAssets.clear();
            gObjectAtomicAssets.clear();
            gLoadedSpecialModels.clear();
            ++gGraphicsRevision;
            gMissionEnvironment.residentModels.clear();
            for (const auto& asset : gVehicleAssets) {
                gMissionEnvironment.residentModels.insert(int32_t(asset.vehicleDefinition.modelId));
            }
            for (auto& voice : gContinuousVoices) {
                if (voice.second.ticket) {
                    voice.second.ticket->cancelled = true;
                }
            }
            gContinuousVoices.clear();
            gMissionCharacterBlends.clear();
            for(const auto& binding:gMissionEnvironment.specialModelNames) {
                gMissionEnvironment.residentModels.erase(binding.first);
                gMissionEnvironment.changedSpecialModels.insert(binding.first);
                gMissionEnvironment.requestedModels.insert(binding.first);
            }
            gMissionEnvironment.buildingModelSwapsChanged=
                !gMissionEnvironment.buildingModelSwaps.empty();
            for(const auto& swap:gMissionEnvironment.buildingSwapStates)
                gMissionEnvironment.buildingSwapCommands.push_back({swap.first,uint32_t(swap.second),false});
            for(const auto& swap:gMissionEnvironment.buildingSwapGroups)
                gMissionEnvironment.buildingSwapCommands.push_back({swap.first,uint32_t(swap.second),true});
            gFrontend=false;
            gGameMenu.close();
            gRuntime.paused=false;
            gRuntime.pauseMenu=false;
            gRuntime.playerTurn={};
            gPlayerCameraLastTick=0;
            gNativeTrafficLastTick=FrameTimeSeconds();
            if (loading) loading->step(6, L"Game loaded");
            gSaveStatus = "Game loaded.";
        }
        gMissionEnvironment.saveMenuRequested=false;gMissionEnvironment.saveGameFinished=true;
        return true;
    }catch(const std::exception& e){gSaveStatus=e.what();return false;}
}

// # The title screen can open the saves before a game has started.
static std::unique_ptr<CRunningScript> SaveMenuScript() {
    if (!gMissionVm.scriptBytes().empty()) return {};
    std::wstring path;
    std::string error;
    CScriptFile file;
    if (!FindRequiredGameScm(gDtzArchive.sourcePath(), gArchiveBrowser.lvzPath(), true, path, error) ||
        !file.loadFromFile(path, error, false) || !file.header().valid) return {};
    auto script = std::make_unique<CRunningScript>();
    script->vcs = true;
    script->vcsOpcodePlatform = gMissionVm.vcsOpcodePlatform;
    script->sharedRetailScript = std::make_shared<const std::vector<uint8_t>>(file.rawBytes());
    return script;
}

static std::wstring SavedGameDate(const std::filesystem::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    FILETIME local{};
    SYSTEMTIME time{};
    wchar_t date[80]{}, clock[80]{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) ||
        !FileTimeToLocalFileTime(&info.ftLastWriteTime, &local) ||
        !FileTimeToSystemTime(&local, &time) ||
        !GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, nullptr, date, 80) ||
        !GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, clock, 80)) return {};
    return std::wstring(date) + L"  " + clock;
}

static std::string SavedGameName(const revcs_save::State& state) {
    const auto& key = state.environment.lastMissionPassedName;
    if (!key.empty()) {
        std::u16string title;
        if (gMissionGxt.lookup(key, "MAIN", title)) {
            const auto name = GxtPlainText(title);
            if (!name.empty()) return name;
        }
        for (const auto& mission : VcsMissionTitles)
            if (key == mission.identity) return mission.english;
    }
    return "Vice City Stories";
}

static SaveMenu::Slot ReadSaveSlot(int number, const CRunningScript& script) {
    SaveMenu::Slot slot;
    const auto files = SaveSlotFiles(number);
    if (files.empty()) {
        slot.name = L"No Save Game Data";
        return slot;
    }
    slot.occupied = true;
    slot.hasOlderCopy = files.size() > 1;
    slot.date = SavedGameDate(files.front());
    auto state = std::make_unique<revcs_save::State>();
    std::string error;
    if (revcs_save::read(files.front(), script, *state, error))
        slot.name = widen(SavedGameName(*state));
    else
        slot.name = L"Cannot read saved game";
    return slot;
}

static std::string SaveSlotLabel(int slot) {
    if (!HasSaveSlot(slot)) return "No Save Game Data";
    const auto script = SaveMenuScript();
    return narrow(ReadSaveSlot(slot, script ? *script : gMissionVm).name);
}

struct CSaveMenuPause {
    bool wasPaused = gRuntime.paused;
    bool wasMenu = gRuntime.pauseMenu;
    bool loaded = false;

    CSaveMenuPause() {
        gSaveSlotsOpen = true;
        gRuntime.paused = true;
        gRuntime.pauseMenu = true;
        CCameraInput input{};
        ReadPcAimMouse(gPreview, false, input);
    }

    ~CSaveMenuPause() {
        if (!loaded) {
            gRuntime.paused = wasPaused;
            gRuntime.pauseMenu = wasMenu;
        }
        gSaveSlotsOpen = false;
        gRecaptureClick = true;
        gAttackHeld = false;
        gJumpHeld = false;
        gVehicleKeyPressed = false;
        gVehicleButton.suspend();
        gRuntime.vehicleEntryInput = {};
        SuspendWeaponKeys();
        gWaitForInputRelease = true;
        gMenuInputEnabledAt = GetTickCount64() + 150;
        ResetFrontendKeyboard();
        gPlayerCameraLastTick = 0;
        gNativeTrafficLastTick = FrameTimeSeconds();
        if (gPreview) {
            SetFocus(gPreview);
            InvalidateRect(gPreview, nullptr, FALSE);
        }
    }
};

static bool OpenSaveMenu(eSaveMenuMode mode) {
    if (gSaveSlotsOpen || gLoading || gGameStartQueued) return false;
    const bool playing = gActive && !gFrontend && !gFrontendBootPending;
    CSaveMenuPause pause;
    if (mode == eSaveMenuMode::Save && (!playing || !CanSaveGame())) {
        MessageBoxW(gMainWindow, L"You cannot save the game right now.", L"Save Game", MB_ICONINFORMATION);
        return false;
    }

    const auto script = SaveMenuScript();
    const auto& source = script ? *script : gMissionVm;
    std::array<SaveMenu::Slot, 8> slots;
    int selected = 0;
    for (int number = 1; number <= 8; ++number) {
        auto& slot = slots[number - 1];
        slot = ReadSaveSlot(number, source);
        if (!selected && slot.occupied == (mode != eSaveMenuMode::Save)) selected = number;
    }
    const auto choice = SaveMenu::Show(gMainWindow, mode, slots, selected, playing);
    if (!choice.slot) return false;

    if (mode == eSaveMenuMode::Delete) {
        if (!DeleteSaveSlot(choice.slot, gSaveStatus)) {
            MessageBoxW(gMainWindow, widen(gSaveStatus).c_str(), L"Delete Game", MB_ICONERROR);
            return false;
        }
        MessageBoxW(gMainWindow, L"Saved game deleted.", L"Delete Game", MB_ICONINFORMATION);
        return true;
    }
    if (mode == eSaveMenuMode::Save) {
        if (!GameSaveSlot(choice.slot, false)) {
            MessageBoxW(gMainWindow, L"The game could not be saved.", L"Save Game", MB_ICONERROR);
            return false;
        }
        MessageBoxW(gMainWindow, L"Game saved.", L"Save Game", MB_ICONINFORMATION);
        return true;
    }
    if (playing) {
        pause.loaded = GameSaveSlot(choice.slot, true, choice.file);
        if (pause.loaded) return true;
    } else {
        // # Check the file before leaving the title screen.
        const auto files = SaveSlotFiles(choice.slot);
        const auto path = choice.file.empty() && !files.empty() ? files.front() : choice.file;
        auto state = std::make_unique<revcs_save::State>();
        if (!path.empty() && revcs_save::read(path, source, *state, gSaveStatus)) {
            gPendingSaveFile = choice.file;
            if (QueueGameStart(choice.slot)) return true;
            gPendingSaveFile.clear();
            MessageBoxW(gMainWindow, L"The game could not be started.", L"Load Game", MB_ICONERROR);
            return false;
        }
    }
    MessageBoxW(gMainWindow, L"This saved game cannot be loaded. Choose a saved game from this version of Vice City Stories.",
                L"Load Game", MB_ICONERROR);
    return false;
}

static void DrawSaveSlots() {
    if (!gActive || gFrontend || gFrontendBootPending ||
        gSaveSlotsOpen || gLoading || gGameStartQueued ||
        !gMissionEnvironment.saveMenuRequested) return;
    gMissionEnvironment.saveMenuRequested = false;
    OpenSaveMenu(eSaveMenuMode::Save);
    gMissionEnvironment.saveGameFinished = true;
}
