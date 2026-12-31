// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PortableCameraView.h"
#include "src/core/Sky.h"
#include "src/peds/PedTravel.h"
#include "src/renderer/Renderer.h"
#include "src/debug/FrameTrace.h"
#include "src/frontend/LoadingScreen.h"
#include "src/control/ServiceCrew.h"
#include "GameSession.h"
#include "Gamepad.h"
#include "src/control/scm/ScriptDebug.h"
#include "src/core/Time.h"
#include "src/peds/PedWaterMotion.h"
#include "src/weapons/DeathGround.h"
#include "src/core/BikeControls.h"
#include "src/animation/WeaponAnimationPolicy.h"
#include "src/control/IntroMission.h"
#include "src/control/CutsceneArchivePaths.h"
#include "src/core/FreeplayInitialization.h"
#include "src/core/Pickups.h"
#include "src/control/CarGenerators.h"
#include "src/audio/radio/VehicleRadio.h"
#include "src/animation/RiderPose.h"
#include "src/audio/radio/RadioStations.h"
#include "src/core/PlayerSpawn.h"
#include "src/control/EmpireEntities.h"
#include "src/core/FileMgr.h"
#include "src/text/GameText.h"
#include "src/debug/SceneryLog.h"
#include "src/core/NativeSceneryVisibility.h"
#include "src/control/Garages.h"
#include "src/vehicles/VehicleSystems.h"
#include "src/world/SafehouseGarages.h"
#include "src/control/MissionVehicle.h"
#include "src/control/MissionVehicleTransform.h"
#include "src/vehicles/HelicopterCoordinates.h"
#include "src/core/RemoteCamera.h"
#include "src/control/ScriptStreaming.h"
#include "src/animation/PedAnimationDependency.h"
#include "src/modelinfo/PedTypes.h"
#include "src/peds/ServiceAssets.h"
#include "src/control/Wanted.h"
#include "src/control/PoliceAssailant.h"
#include "src/peds/GangResponse.h"
#include "src/renderer/Radar.h"
#include "src/control/ScriptObject.h"
#include "src/control/ScriptCharacterObjectContact.h"
#include "src/control/ScriptObjectContact.h"
#include <optional>
#include "src/world/FerrisWheel.h"
#include "src/world/FerrisPlacement.h"
#include "src/control/ScriptWorld.h"
#include "src/core/HostQueries.h"
#include "src/control/Script.h"
#include "src/control/ScriptHost.h"
#include "src/core/DynamicPlacement.h"
#include "src/control/ScriptGame.h"
#include "src/vehicles/VehicleTasks.h"
#include "src/control/ScriptVehicleAnimation.h"
#include "src/vehicles/VehiclePoseQuery.h"
#include "src/vehicles/VehicleVictimRecovery.h"
#include "src/vehicles/VehicleBailout.h"
#include "src/peds/PedAppearance.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/HelicopterExit.h"
#include "src/vehicles/VehiclePassengers.h"
#include "src/modelinfo/ModelBounds.h"
#include "src/weapons/Weapon.h"
#include "src/peds/HeadCheats.h"
#include "src/weapons/WeaponAttachment.h"
#include "src/animation/SwimmingPose.h"
#include "src/animation/FallPose.h"
#include "src/animation/PedRoutinePose.h"
#include "src/animation/AimPose.h"
#include "src/peds/Population.h"
#include "src/peds/WaitAnimation.h"
#include "src/peds/Population.h"
#include "src/vehicles/VehicleWheels.h"
#include "src/renderer/DrawHud.h"
#include "src/control/ScriptCamera.h"
#include "src/core/CameraFOV.h"
#include "src/animation/CrouchPose.h"
#include "src/peds/ScriptedLook.h"
#include "src/core/Attachment.h"
#include "src/peds/PedHit.h"
#include "src/core/Pad.h"
#include "src/audio/CharacterSoundEvents.h"
#include "src/audio/VehicleEntryAudioEvents.h"
#include "src/audio/CarjackImpactAudio.h"
#include "src/peds/FootstepMarks.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include "src/text/Utf.h"
#include <iostream>
#include <set>
#include <sstream>
#include "Checkpoint.h"
#include "SaveSlots.h"

namespace {
std::string lower(std::string value) {
    for (char& c : value) c = char(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
constexpr float radians = .01745329251994329577f;

std::string textUtf8(const std::u16string& text) {
    return VcsUtf::toUtf8<char16_t>(text,VcsUtf::InvalidInput::Replace);
}

void prepareWeaponPose(CPedAnimations& animation, CAnimationBlendState& blend,
    const CGame& runtime, size_t weapon, bool aiming, bool reloading,
    bool moving, uint32_t shotSerial, float seconds, int pedGroup = -1, bool police = false,
    uint32_t meleeSequence = 0) {
    blend.weaponAnimationTime = -1.0f;
    if (weapon >= runtime.weapons.size()) {
        blend.weaponAiming = false;
        blend.weaponReloading = false;
        blend.upperActive = false;
        blend.weaponIndex = SIZE_MAX;
        blend.weaponAimBlend = blend.weaponAimTime = 0;
        blend.weaponAimWasActive = false;
        blend.weaponAimIk = {};
        blend.weaponAimDirectionValid = false;
        return;
    }
    const bool newShot = shotSerial != blend.weaponShotSerial;
    if (blend.weaponIndex != weapon) {
        blend.weaponIndex = weapon;
        blend.upperActive = false;
        blend.weaponReloading = false;
        blend.weaponShotSerial = shotSerial;
        blend.upperStartedAt = seconds;
        blend.weaponAimBlend = blend.weaponAimTime = 0;
        blend.weaponAimWasActive = false;
        blend.weaponAimIk = {};
    }
    if (newShot || reloading != blend.weaponReloading) {
        blend.upperStartedAt = seconds;
        blend.upperActive = newShot || reloading;
    }
    blend.weaponShotSerial = shotSerial;
    const auto& definition = runtime.weapons[weapon];
    blend.weaponAiming = aiming && definition.fireType != 0;
    blend.weaponReloading = reloading;
    if(!animation.selectWeaponAction(definition,
        reloading ? "reload" : blend.upperActive ? "fire" : "aim",
        moving, definition.fireType == 0 ? meleeSequence : shotSerial, pedGroup, aiming, police)) {
        blend.weaponAiming=false;
        blend.weaponReloading=false;
        blend.upperActive=false;
    }
}
}

std::string CLinuxSession::translateMissionText(const std::string& key, const std::string& table) const {
    if (key.empty()) return {};
    std::u16string text;
    if (!missionGxt.lookup(key, table, text)) return key;
    return textUtf8(text);
}

std::string CLinuxSession::briefMessageText(const CScriptWorld::Message& message) const {
    return textUtf8(MissionFormattedText(environment,message.key,message.numbers,message.stringKey));
}

bool CLinuxSession::loadGame(const std::filesystem::path& path, std::string& error) {
    stopGame();
    worldLoaded = false;
    areas.clear();
    sceneryReport={};
    nativeMarkerModels.clear();
    missionAssets.clear();
    compiledWorldAssets.clear();
    missionBlends.clear();
    weaponAssets.clear();
    vehicleAssets.clear();
    pedestrianAssets.clear();
    pedestrianBlends.clear();
    vehicles.clear();
    pedestrians.clear();
    playerLoaded = false;
    playerPoints.clear();
    error.clear();
    const auto dtz = GameArchiveAt(path);
    if (dtz.empty()) {
        statusMessage = error = "Select GAME.DTZ, GAME.BIN or the game directory containing it.";
        return false;
    }
    gameDirectory = std::filesystem::absolute(dtz).parent_path();

    // # Look for the script, text, maps and cutscenes in one pass.
    std::filesystem::path scm;
    std::set<std::filesystem::path> areaFiles;
    std::vector<std::filesystem::path> cutsceneFiles, textFiles;
    for (const auto& folder : NativeGameFolders(dtz)) {
        std::error_code scanError;
        std::filesystem::directory_iterator cursor(folder,
            std::filesystem::directory_options::skip_permission_denied, scanError), end;
        for (; !scanError && cursor != end; cursor.increment(scanError)) {
            const auto& file = cursor->path();
            const auto extension = NativePathLower(file.extension().u8string());
            if (extension != ".scm" && extension != ".lvz" && extension != ".gxt" &&
                extension != ".dir" && extension != ".img") continue;
            std::error_code fileError;
            if (!cursor->is_regular_file(fileError)) continue;
            if (extension == ".lvz") areaFiles.insert(file);
            else if (extension == ".gxt") textFiles.push_back(file);
            else if (extension == ".scm") {
                if (scm.empty() && NativePathLower(file.filename().u8string()) == "main.scm")
                    scm = file;
            } else {
                cutsceneFiles.push_back(file);
            }
        }
    }
    if (scm.empty()) {
        statusMessage = error = "MAIN.SCM is missing.";
        return false;
    }
    if (areaFiles.empty()) {
        statusMessage = error = "No matching LVZ and IMG map files were found in the game folders.";
        return false;
    }
    if (!archive.loadFromFile(dtz.wstring(), error)) { statusMessage = error; return false; }
    if (archive.gameVariant() != eDtzGameVariant::Vcs) {
        statusMessage = error = "Select the game files for Vice City Stories.";
        return false;
    }
    if (!archive.hasCompanionImg()) {
        error = "GTA3PSP.IMG or GTA3PS2.IMG is missing or does not match the game files.";
        if (!archive.companionStatus().empty()) error += " " + archive.companionStatus();
        statusMessage = error;
        return false;
    }
    if (!script.loadFromFile(scm.wstring(), error, false)) { statusMessage = error; return false; }
    missionGxt = {};
    for (auto language : {gUiLanguage, eUiLanguage::English}) {
        if (VcsGameText::load(missionGxt, {}, language, "VCS", textFiles)) {
            script.applyRetailMissionTitles(missionGxt);
            break;
        }
        if (language == eUiLanguage::English) break;
    }
    constexpr std::array<uint8_t, 2> markerTypes{6, 7};
    for(uint8_t type:markerTypes) {
        CModelFile marker;
        if(!marker.loadNativeMarker(archive.unpackedBytes(),vcs(),type,error)) {
            statusMessage="Map marker "+std::to_string(type)+": "+error;
            error=statusMessage;
            return false;
        }
        nativeMarkerModels.emplace(type,std::move(marker));
    }
    for(uint8_t type:std::array<uint8_t,3>{1,3,8}) {
        CModelFile marker;
        std::string markerError;
        if (marker.loadNativeMarker(archive.unpackedBytes(),true,type,markerError))
            nativeMarkerModels.emplace(type,std::move(marker));
    }
    for (const auto& lvz : areaFiles) {
        auto area = std::make_unique<CArchiveBrowser>();
        if (!area->loadLvzWithCompanionImg(lvz.wstring(), error)) {
            error = "World area " + lvz.filename().string() + ": " + error;
            statusMessage = error; return false;
        }
        area->applyVerifiedVcsWorldNames(archive);
        areas.push_back(std::move(area));
    }
    auto scenery=std::make_unique<CArchiveBrowser>();
    if(!scenery->loadNativeScenery(archive,sceneryReport,error)) {
        statusMessage="Vegetation and objects: "+error;
        return false;
    }
    nativeSceneryNeedsRefresh=false;
    WriteSceneryReport(std::clog,sceneryReport,archive.companionImgPath());
    SaveSceneryReport(sceneryReport,archive.companionImgPath(),
        gameDirectory/"reVCS-Scenery.log");
    if(!scenery->placements().empty())areas.push_back(std::move(scenery));
    const auto cutsceneArchive=FindCutsceneArchive(cutsceneFiles,vcs(),archive.isPsp());
    mocap = CMocapArchive{};
    if (cutsceneArchive.valid() &&
        !mocap.load(cutsceneArchive.directory,cutsceneArchive.image,error)) {
        statusMessage = "Cutscene files: " + error;
        return false;
    }
    if (!preparePlayer(error)) { statusMessage = error; return false; }
    worldLoaded = true;
    statusMessage = "VCS game loaded: " +
        std::to_string(areaFiles.size()) + " world area(s), " + std::to_string(script.missions().size()) +
        " missions. " + sceneryReport.summary();
    error.clear();return true;
}

bool CLinuxSession::loadGameplayModels(const std::string& name,
    std::vector<CGameModel>& assets,std::string& error) const {
    if(!revcsLoadModels(archive,{name},assets,error))return false;
    return true;
}

void CLinuxSession::setPlayerAsset(CGameModel&& asset) {
    player=std::move(asset);
}

bool CLinuxSession::preparePlayer(std::string& error) {
    std::vector<CGameModel> assets;
    if (!revcsLoadModels(archive, {"plr"}, assets, error) || assets.empty()) return false;
    setPlayerAsset(std::move(assets.front()));
    if (!playerAnimation.load(archive, true, error)) return false;
    if (!pedestrianAnimation.load(archive, false, error)) return false;
    playerBlend = {};
    playerPoints.clear();
    if (!playerAnimation.sampleTree(player.model, ePedMotion::Idle, 0,
        playerBlend, playerPoints, error)) return false;
    playerLoaded = true;
    return true;
}

bool CLinuxSession::startGame(std::string& error, bool requireCutscenes) {
    if (!worldLoaded) {
        error = "Open the Vice City Stories game files before starting a new game.";
        return false;
    }
    if (requireCutscenes && !mocap.available()) {
        error = "VCS needs MOCAPPS2.DIR and MOCAPPS2.IMG or MOCAPPSP.DIR and MOCAPPSP.IMG.";
        statusMessage = error; return false;
    }
    if(std::filesystem::path(player.name).stem().u8string()!="plr"&&
        !preparePlayer(error))return false;
    const bool invertedMap=environment.invertedMap;
    const bool aggressivePedestrians=runtime.aggressivePedestrians;
    const bool collisionOccupantDamage=runtime.collisionOccupantDamage;
    stopGame();
    if(mission.state==eMissionState::Unsupported) {
        error=mission.diagnostic;
        statusMessage=error;
        return false;
    }
    environment = CScriptWorld{};
    if (!archive.isPsp())
        environment.nativeRandomState = Ps2VcsStartupSeed(
            uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));
    environment.weatherState.previous=environment.weatherState.current=4;
    environment.invertedMap=invertedMap;
    for (uint32_t type = 0; type < 23; ++type) {
        CPedTypeRecord record;
        if (PedTypeRecord(archive.unpackedBytes(), vcs(), type, record))
            environment.pedTypeThreats[int32_t(type)] = record.threats;
    }
    mission = CRunningScript{};
    runtime.reset(0, 0, 12);
    runtime.aggressivePedestrians=aggressivePedestrians;
    runtime.collisionOccupantDamage=collisionOccupantDamage;
    escalatorStepAsset.reset();escalatorAssetStatus.clear();
    if(!DecodeEscalators(archive.unpackedBytes(),vcs(),runtime.escalators,error)) {
        statusMessage=error;return false;
    }
    if(!runtime.escalators.escalators.empty()) {
        auto asset=std::make_unique<CGameModel>();
        if(LoadGameEscalatorStep(archive,runtime.escalators.stepModel,*asset,escalatorAssetStatus))
            escalatorStepAsset=std::move(asset);
        else if(escalatorAssetStatus.find("PS2 DMA/VIF/VU/FIFO [")!=std::string::npos) {
            error=statusMessage=escalatorAssetStatus;
            return false;
        }
    }
    runtime.vehicles.resize(Pools::Vehicles);
    runtime.missionEnvironment = &environment;
    runtime.livePaths = archive.nativeWorld().paths;
    LoadArchivedEntryExits(archive,runtime.entryExits);
    runtime.crime.vcs = vcs();
    runtime.playerCanSwim = vcs();
    runtime.playerStats = player.pedStats;
    if (!LoadGameWeapons(archive, runtime.weapons, weaponAssets, error)) {
        statusMessage = error;
        return false;
    }
    playerAnimation.configureCombatDefinitions(runtime.weapons, &player.model);
    runtime.inventory.resize(runtime.weapons.size());
    if (!runtime.inventory.empty()) runtime.inventory.front().owned = true;
    vehicles.clear(); pedestrians.clear(); vehicleAssets.clear(); pedestrianAssets.clear();
    pedestrianBlends.clear(); missionAssets.clear(); compiledWorldAssets.clear();
    missionBlends.clear();
    runtime.modelDefinitions.clear(); runtime.modelExtents.clear(); runtime.modelWheelRadii.clear();
    if (!LoadGamePopulation(archive,player.model,player.name,
        pedestrianAssets,vehicleAssets,error)) {statusMessage=error;return false;}
    if(!LoadServicePedestrians(archive,pedestrianAssets,&error)) {
        statusMessage=error;
        return false;
    }
    std::set<int32_t> populationModels;
    for(const auto& asset:pedestrianAssets)if(asset.pedStats.valid)
        populationModels.insert(int32_t(asset.pedStats.modelId));
    if(!PreparePedModelAnimations(archive,populationModels,{},
        playerAnimation,pedestrianAnimation,error)) {statusMessage=error;return false;}
    // # Load the animations before placing each pedestrian.
    pedestrianAnimationStatus.clear();
    for(const auto& asset:pedestrianAssets)if(asset.pedStats.valid) {
        std::string groupError;
        if(!pedestrianAnimation.selectLocomotionGroup(asset.pedStats.animationGroup,groupError)) {
            pedestrianAnimation.loadAnimationGroup(archive,asset.pedStats.animationGroup,groupError);
            if(!pedestrianAnimation.selectLocomotionGroup(asset.pedStats.animationGroup,groupError)&&
                pedestrianAnimationStatus.empty())
                pedestrianAnimationStatus="Pedestrian "+asset.name+" animation group "+
                    std::to_string(asset.pedStats.animationGroup)+": "+groupError;
        }
    }
    for(const auto& asset:pedestrianAssets) {
        runtime.pedestrianModelStats.push_back(asset.pedStats);
        runtime.pedestrianModelRoles.push_back(ServicePedestrianRole(asset.name,vcs(),asset.pedStats));
        if(asset.pedStats.valid)environment.residentModels.insert(int32_t(asset.pedStats.modelId));
    }
    if(!DecodePedestrianGroups(archive.unpackedBytes(),vcs(),
        runtime.pedestrianGroups,error)) {statusMessage=error;return false;}
    auto ambientVehicles=std::move(vehicleAssets);vehicleAssets.clear();
    for(auto& asset:ambientVehicles)registerVehicleAsset(std::move(asset));
    runtime.pedestrianWalkSpeed=pedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
    runtime.pedestrianRunSpeed=pedestrianAnimation.locomotionSpeed(ePedMotion::Run);
    playerBlend = {};
    playerPosition = {}; playerHeading = 0;
    animationTime = 0; millisecondRemainder = 0;
    bindEnvironment();
    if(!VcsFerrisWheel::configure(environment,archive.unpackedBytes(),vcs(),error)) {
        statusMessage=error;return false;
    }
    std::vector<uint32_t> offsets;
    for (const auto& entry : script.missions()) offsets.push_back(entry.binaryOffset);
    const auto opcodePlatform = archive.isPsp() ? eVcsOpcodePlatform::Psp :
        eVcsOpcodePlatform::Ps2;
    if (!program.start(script.rawBytes(), script.header().mainScriptOffset, offsets, mission, environment,
        vcs(), opcodePlatform)) {
        error = program.status(); statusMessage = error; return false;
    }
    ConfigureIntroMission(environment,script,vcs(),true);
    mission.environment = &environment;
    running = playingGame = true;
    gameStart.newGame();
    paused = false;
    ResetStoriesCamera(camera, playerPosition, playerHeading);
    statusMessage = "Game is running.";
    if(!escalatorAssetStatus.empty())statusMessage+=" "+escalatorAssetStatus;
    if(!pedestrianAnimationStatus.empty())statusMessage+=" "+pedestrianAnimationStatus;
    error.clear();return true;
}

bool CLinuxSession::startTest(std::string& error) {
    if (!startGame(error, false)) return false;
    program.stop(); playingGame = false;
    gameStart.cancel();
    const auto opcodePlatform = archive.isPsp() ? eVcsOpcodePlatform::Psp :
        eVcsOpcodePlatform::Ps2;
    if(!InitializeFreeplayScm(script,vcs(),environment,error,opcodePlatform,&program,&mission)) {
        fail(error);
        return false;
    }
    ConfigureIntroMission(environment,script,vcs(),false);
    std::string restartCatalogWarning;
    if(!LoadPlayerRestartDefinitions(environment,script.rawBytes(),script.header().mainScriptOffset,
        script.header().mainScriptSize,vcs(),error,opcodePlatform)) {
        restartCatalogWarning=error;
        error.clear();
    }
    mission.state = eMissionState::Idle;
    environment.control = true;
    const CVector origin{-1593.0f, -143.0f, 14.0f};

    CPlayerSpawn spawn;
    if (!archive.ensureNativeCollision(origin,error) ||
        !FindGameSpawn(archive.nativeWorld(),origin,spawn)) {
        if (error.empty()) error = "Could not find a safe place for the player to stand.";
        fail(error);return false;
    }
    playerPosition = spawn.position;
    playerHeading = spawn.heading;
    environment.x = playerPosition.x;
    environment.y = playerPosition.y;
    environment.z = playerPosition.z;
    environment.heading = playerHeading-90;
    runtime.playerPosition = playerPosition;
    environment.currentWorldLevel=archive.nativeWorld().zones.worldLevelAt(playerPosition,environment.currentWorldLevel);
    ResetStoriesCamera(camera, playerPosition, playerHeading);
    statusMessage = "Test is running.";
    if(!pedestrianAnimationStatus.empty())statusMessage+=" "+pedestrianAnimationStatus;
    if(!restartCatalogWarning.empty())
        statusMessage += " Restart points unavailable: " + restartCatalogWarning;
    error.clear();return true;
}

CLinuxSession::CLinuxSession() = default;
CLinuxSession::~CLinuxSession() = default;

bool CLinuxSession::requestCutsceneSkip() {
    if (!environment.cutscene.playing) return false;
    cutscene.skip(environment);
    return true;
}

void CLinuxSession::stopGame() {
    pspPedLookBehindActive = false;
    archive.bindScriptCollisionWorld(nullptr);
    running = playingGame = false;
    runtime.scriptTimeFrozen = false;
    gameStart.cancel();
    paused = false;
    program.stop(); cutscene.clear();
    environment.introMissionProtected = environment.introMissionRestartQueued = false;
    const bool modelsChanged=ResetChangesNativeScenery(archive);
    archive.resetBuildingSwaps();
    DisableEscalators(runtime.escalators,archive.nativeWorld());
    for(const auto& area:areas)area->resetBuildingSwaps();
    environment.buildingModelSwaps.clear();
    environment.buildingModelSwapsChanged=false;
    environment.buildingSwapCommands.clear();
    environment.invisibleNativeObjects.clear();
    environment.nativeObjectVisibilityChanged=false;
    environment.cutscene = {};
    ClearGameTarget(runtime);
    mission.state = eMissionState::Idle;
    nativeSceneryNeedsRefresh=nativeSceneryNeedsRefresh||modelsChanged;
    if(nativeSceneryNeedsRefresh) {
        std::string error;
        if(!refreshNativeScenery(error)) {fail(error);return;}
    }
    for(const auto& area:areas)area->synchronizeNativeSceneryTransforms(archive.nativeWorld());
    statusMessage = worldLoaded ? "Stopped." : "Open GAME.DTZ or a game directory.";
}

bool CLinuxSession::restartIntroMission(std::string& error) {
    const int32_t slot = environment.introMissionSlot;
    if(!program.active() || slot < 0 || slot!=FindIntroMissionSlot(script,vcs()) ||
        !PrepareIntroMissionRestart(runtime,environment,playerPosition,vcs(),error)) return false;
    playerPosition={environment.x,environment.y,environment.z};
    playerHeading=environment.heading+90.0f;
    cutscene.discard(environment);
    playerBlend = {};
    playerMotion = ePedMotion::Idle;
    if(!program.restartMission(slot,mission)) {
        error = program.status();
        if(error.empty()) error = "The opening mission could not restart.";
        return false;
    }
    ResetStoriesCamera(camera,playerPosition,playerHeading);
    statusMessage = "Restarted the opening mission.";
    error.clear();
    return true;
}

bool CLinuxSession::updatePlayerRestart() {
    auto& state=runtime.playerRestart;
    const auto cause=environment.criticalMissionRestartRequested?eRestartCause::Critical:
        runtime.busted?eRestartCause::Arrest:
        runtime.health<=0?eRestartCause::Death:
        environment.introMissionRestartQueued?eRestartCause::Critical:eRestartCause::None;
    if(cause!=eRestartCause::None&&state.canBegin()&&
        BeginPlayerRestart(runtime,environment,state,cause,false)) {
        if(!state.introMissionRestart && program.active())program.failMission(mission,cause==eRestartCause::Arrest?
            "Mission failed: Busted.":"Mission failed: Wasted.");
        else if(!state.introMissionRestart)mission.handleDeathArrest(cause==eRestartCause::Arrest?
            eMissionFailure::Arrest:eMissionFailure::Death);
        cutscene.discard(environment);
        environment.camera.active=environment.camera.cutsceneOwned=false;
        environment.camera.restoreRequested=true;environment.widescreen=false;
    }
    if(!state.active())return true;
    const auto step=StepPlayerRestart(state,environment.gameMilliseconds);
    if(step.resurrectionRequested) {
        if(state.cause==eRestartCause::Death)
            ApplyPlayerRestartPresentation(runtime,environment,state);
        if(state.introMissionRestart) {
            std::string error;
            if(!restartIntroMission(error)) fail(error);
            return false;
        }
        CRestartPoint point;std::string error;
        if(!ApplyPlayerRestart(runtime,environment,vehicles,state,playerPosition,vcs(),true,point,error)) {
            statusMessage=error;return false;
        }
        playerPosition=point.position;playerHeading=point.heading;playerBlend={};
        playerMotion=ePedMotion::Idle;
        ResetStoriesCamera(camera,playerPosition,playerHeading);
    }
    if(step.controlReleased)ReleasePlayerRestartControl(runtime,environment);
    ApplyPlayerRestartPresentation(runtime,environment,state);
    return true;
}

void CLinuxSession::fail(const std::string& error) {
    ReleaseFailedMissionPresentation(environment);
    statusMessage = error;
    mission.state = eMissionState::Unsupported;
    mission.diagnostic = error;
    running = false;
}

void CLinuxSession::registerVehicleAsset(CGameModel asset) {
    const size_t index=vehicleAssets.size();
    playerAnimation.configureVehicleAnimations(asset.vehicleDefinition,&player.model);
    playerAnimation.alignMotorcycleDriver(asset.vehicleDefinition,asset.model,player.model);
    runtime.modelDefinitions.push_back(asset.vehicleDefinition);
    runtime.modelServiceRoles.push_back(ServiceVehicleRole(asset.name));
    runtime.modelNames.push_back(ServiceModelStem(asset.name));
    float halfWidth=.1f,halfLength=.1f,minZ=1e9f,maxZ=-1e9f;
    for(const auto& point:asset.model.previewPoints()) {
        if(std::isfinite(point.x))halfWidth=std::max(halfWidth,std::fabs(point.x));
        if(std::isfinite(point.y))halfLength=std::max(halfLength,std::fabs(point.y));
        if(std::isfinite(point.z)) {minZ=std::min(minZ,point.z);maxZ=std::max(maxZ,point.z);}
    }
    runtime.modelExtents.push_back({std::clamp(halfWidth,.2f,12.0f),
        std::clamp(halfLength,.5f,18.0f),std::clamp(asset.vehicleDefinition.bodyRoofHeight(maxZ-minZ),.5f,10.0f)});
    runtime.modelWheelRadii.push_back(DecodedWheelRadius(asset.model.previewPoints(),asset.model.previewTriangles()));
    if(asset.vehicleDomain==eVehicleDomain::Road)runtime.roadModels.push_back(index);
    if(asset.vehicleDomain==eVehicleDomain::Water)runtime.waterModels.push_back(index);
    environment.residentModels.insert(int32_t(asset.vehicleDefinition.modelId));
    vehicleAssets.push_back(std::move(asset));
}

bool CLinuxSession::constructMissionVehicle(int32_t handle, std::string& error) {
    revcs::MissionVehicles pool{
        runtime, environment, vehicles, archive, playerPosition, vcs(), revcs::VehicleSpawn::Synchronize,
        [this](uint32_t model, std::string& message) {
            for (const auto& definition : runtime.modelDefinitions)
                if (definition.modelId == model) return true;
            CGameModel asset;
            if (!LoadGameVehicle(archive, model, asset, message))
                return false;
            registerVehicleAsset(std::move(asset));
            return true;
        },
        {}
    };
    return pool.construct(handle, error);
}

bool CLinuxSession::prepareRequestedModels(std::string& error) {
    CFrameTraceScope timing(VcsSubsystem(eSubsystem::ModelRequests));
    std::set<int32_t> requested = environment.requestedModels;
    requested.insert(environment.empireRequestedModels.begin(),environment.empireRequestedModels.end());
    for(const auto& entity:environment.animatedEmpireEntities)if(entity.model>=0)requested.insert(entity.model);
    for (const auto& entry : environment.missionCharacters) if(entry.second.alive) requested.insert(entry.second.model);
    for (const auto& entry : environment.missionVehicles) if(!entry.second.deleted) requested.insert(entry.second.model);
    for (const auto& pickup : environment.pickups)
        if (!pickup.removed && !pickup.unavailable && pickup.type != 0 && pickup.model >= 0 &&
            pickup.modelNameOverride.empty() && std::hypot(pickup.x-playerPosition.x,pickup.y-playerPosition.y)<180)
            requested.insert(pickup.model);
    const auto requiredModels=requested;
    for (const auto& object : environment.objects)
        if (NativeModelTimeVisible(NativeObjectTime(archive.unpackedBytes(), object.model, vcs()),
                runtime.clockHour))
            requested.insert(object.model);
    for (int32_t changed : environment.changedSpecialModels) {
        missionAssets.erase(changed);compiledWorldAssets.erase(changed);environment.residentModels.erase(changed);
    }
    environment.changedSpecialModels.clear();
    if (environment.residentPlayerModel) {
        const int32_t model = environment.residentPlayerModel();
        if (VcsLivePlayerModel(environment, model) &&
            !VcsNeedsSeparateModelAsset(environment, model)) requested.erase(model);
    }
    if (!PreparePedModelAnimations(archive, requested, environment.residentModels,
        playerAnimation, pedestrianAnimation, error)) return false;
    for (int32_t model : requested) {
        if(model<0)continue;
        if(environment.residentModels.count(model)&&(missionAssets.count(model)||compiledWorldAssets.count(model)||
            std::any_of(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
                [model](const auto& definition){return definition.modelId==uint32_t(model); })))continue;
        if (!environment.specialModelNames.count(model) &&
            VehicleDomain(archive.unpackedBytes(), uint32_t(model), vcs()) != eVehicleDomain::Unknown) {
            CGameModel asset;
            if (LoadGameVehicle(archive, uint32_t(model), asset, error)) {
                registerVehicleAsset(std::move(asset));
                environment.residentModels.insert(model); continue;
            }
        }
        std::string name;
        const auto special = environment.specialModelNames.find(model);
        if (special != environment.specialModelNames.end()) name = special->second;
        else { size_t index=0; archive.findModelDirEntryByModelId(uint32_t(model),index,name); }
        std::vector<CGameModel> assets;
        if (name.empty() || !loadGameplayModels(name,assets,error) || assets.empty()) {
            // # Some objects are stored in the world file.
            bool loaded=false;std::string compiledError;
            if(special==environment.specialModelNames.end()&&NativeModelAvailable(archive,model))
                for(size_t source=0;source<areas.size();++source) {
                    CompiledWorldAsset asset;asset.sourceArea=source;
                    if(!areas[source]->decodeDynamicModel(uint32_t(model),asset.geometry,compiledError))continue;
                    compiledWorldAssets[model]=std::move(asset);
                    environment.residentModels.insert(model);loaded=true;break;
                }
            if(loaded) {error.clear();continue;}
            // # An object can have collision before its model loads.
            if(!requiredModels.count(model)&&special==environment.specialModelNames.end()&&
                NativeModelAvailable(archive,model)) {error.clear();continue;}
            if(error.empty())error=compiledError;
            error = "Model " + std::to_string(model) + " (" + name + ") could not be read: " + error;
            return false;
        }
        missionAssets.emplace(model,std::move(assets.front()));
        environment.residentModels.insert(model);
    }
    for(const auto& pickup:environment.pickups) {
        if(pickup.removed || pickup.unavailable || pickup.type==0 ||
            (pickup.modelNameOverride.empty() && pickup.model>=0) ||
            std::hypot(pickup.x-playerPosition.x,pickup.y-playerPosition.y)>=180)continue;
        const int32_t key=pickup.modelNameOverride.empty()?pickup.model:INT32_MIN+std::max(0,pickup.handle);
        if(missionAssets.count(key))continue;
        std::vector<CGameModel> assets;
        std::string pickupError;
        const auto name=pickup.modelNameOverride.empty()?script.scriptObjectName(pickup.model):pickup.modelNameOverride;
        if(!name.empty() && loadGameplayModels(name,assets,pickupError) && !assets.empty())
            missionAssets.emplace(key,std::move(assets.front()));
    }
    for (const auto& bank : environment.requestedAnimationBanks)
        if (!playerAnimation.loadAnimationBank(archive,bank,error) ||
            !pedestrianAnimation.loadAnimationBank(archive,bank,error)) return false;
    for (int32_t group : environment.requestedAnimationGroups)
        if (!playerAnimation.loadAnimationGroup(archive,group,error) ||
            !pedestrianAnimation.loadAnimationGroup(archive,group,error)) return false;
    return true;
}

void CLinuxSession::bindEnvironment() {
    environment.constructMissionVehicle = [this](int32_t handle, std::string& error) {
        return constructMissionVehicle(handle, error);
    };
    environment.vehicleFlightAvailable=[this](int32_t handle) {
        const auto found=environment.missionVehicles.find(handle);
        return found!=environment.missionVehicles.end()&&!found->second.deleted&&
            DecodeVehicleDefinition(archive.unpackedBytes(),uint32_t(found->second.model),vcs()).hasNativeFlyingHandling;
    };
    environment.missionFlagSet=[this] {
        const auto& globals=program.active()?program.persistentSaveGlobals():mission.globals;
        const int32_t flag=environment.declaredMissionFlag;
        return flag>=0&&size_t(flag)<globals.size()&&globals[size_t(flag)]==1;
    };
    environment.nativeTimeScaleSource=[this] {
        return AdrenalineTimeScale(runtime,environment.nativeTimeScale);
    };
    environment.pagerText = [this](const std::string& key) {
        std::u16string text;
        if (key.empty()) return text;
        if (!missionGxt.lookup(key, environment.missionText, text)) {
            return std::u16string(key.begin(), key.end());
        }
        return text;
    };
    environment.findScriptVehiclesInArea=[this](const std::array<float,4>& bounds,int32_t model,uint32_t flags) {
        using World=CScriptWorld;
        std::vector<int32_t> result;
        const auto inside=[&](float x,float y) {
            return x>=bounds[0]&&x<=bounds[2]&&y>=bounds[1]&&y<=bounds[3];
        };
        for(auto entry=environment.missionVehicles.rbegin();entry!=environment.missionVehicles.rend();++entry) {
            const auto& vehicle=entry->second;
            if(vehicle.spawnedSlot>=0||vehicle.deleted||!inside(vehicle.x,vehicle.y)||
                (model>=0&&vehicle.model!=model)||
                ((flags&World::VehicleAreaAmbient)&&vehicle.persistent)||
                ((flags&World::VehicleAreaAlive)&&vehicle.health<=0))continue;
            if((flags&World::VehicleAreaRoad)&&
                (vehicle.model<0||DecodeVehicleDefinition(archive.unpackedBytes(),
                    uint32_t(vehicle.model),vcs()).domain!=eVehicleDomain::Road))continue;
            result.push_back(entry->first);
        }
        for(size_t count=std::min(vehicles.size(),runtime.vehicles.size());count>0;--count) {
            const size_t slot=count-1;
            auto& vehicle=runtime.vehicles[slot];
            const auto& actor=vehicles[slot];
            const auto scripted=environment.missionVehicles.find(vehicle.scriptHandle);
            if(scripted!=environment.missionVehicles.end()&&scripted->second.deleted)continue;
            if((flags&World::VehicleAreaAmbient)&&(vehicle.generator>=0||vehicle.savedGarage>=0||
                (vehicle.scriptHandle>=0&&(scripted==environment.missionVehicles.end()||scripted->second.persistent))))continue;
            if((flags&World::VehicleAreaRoad)&&vehicle.nativeDefinition.domain!=eVehicleDomain::Road)continue;
            if((flags&World::VehicleAreaAlive)&&vehicle.health<=0)continue;
            const int32_t id=int32_t(vehicle.nativeDefinition.modelId);
            if(model>=0&&model!=id)continue;
            const bool moved=scripted!=environment.missionVehicles.end()&&scripted->second.movedByScript;
            const float x=moved?scripted->second.x:actor.position.x;
            const float y=moved?scripted->second.y:actor.position.y;
            if(!inside(x,y))continue;
            if(scripted!=environment.missionVehicles.end()) {result.push_back(scripted->first);continue;}
            if(environment.nextMissionVehicleHandle==INT32_MAX)break;
            const int32_t handle=environment.nextMissionVehicleHandle++;
            World::VehicleScriptState state;
            state.model=id;state.spawnedSlot=int32_t(slot);state.x=actor.position.x;
            state.y=actor.position.y;state.z=actor.position.z;state.heading=actor.yaw-90;
            state.health=vehicle.health;state.alive=vehicle.health>0;state.speed=vehicle.speed;
            state.persistent=false;
            state.canBeDamaged=vehicle.canBeDamaged;state.onlyDamagedByPlayer=vehicle.onlyDamagedByPlayer;
            state.damageProofs=vehicle.damageProofs;state.heavy=vehicle.heavy;
            environment.missionVehicles.emplace(handle,state);vehicle.scriptHandle=handle;
            result.push_back(handle);
        }
        return result;
    };
    environment.clearVehicleSpawnSpace=[this](int32_t handle) {
        ClearMissionVehicleSpace(runtime,vehicles,environment,archive.nativeWorld(),handle);
    };
    runtime.playerTurn={};
    runtime.playerTurnClips=turnBank.clips;
    runtime.extendedTurnsAvailable=turnBank.clips.hasStandingPair();
    runtime.reactionBindings.duration=[this](int32_t id,int32_t group) {return playerAnimation.retailAnimationDuration(id,group);};
    runtime.reactionBindings.associationFlags=[this](int32_t id,int32_t group,uint16_t& flags) {
        return playerAnimation.retailAnimationAssociationFlags(id,group,flags);
    };
    runtime.reactionBindings.rootDelta=[this](int32_t id,int32_t group,float from,float to) {
        return playerAnimation.retailAnimationRootDelta(player.model,id,group,from,to);
    };
    runtime.reactionBindings.contactTime=[this](int32_t id,int32_t group,uint32_t bone) {
        return playerAnimation.retailAnimationContactTime(player.model,id,group,bone);
    };
    runtime.reactionBindings.fightMove=[this](uint32_t entry) {
        return PlayerNativePairedMove(runtime,entry);
    };
    runtime.reactionBindings.frontGripDistance=[this](const CReactionTarget& target) {
        const CModelFile* model=nullptr;
        if(target.kind==eReactionTargetKind::Ambient&&size_t(target.handle)<runtime.pedestrians.size()&&
            !pedestrianAssets.empty()) {
            const auto index=runtime.pedestrians[size_t(target.handle)].model%pedestrianAssets.size();
            model=&pedestrianAssets[index].model;
        } else if(target.kind==eReactionTargetKind::Mission) {
            const auto found=missionAssets.find(int32_t(target.model));
            if(found!=missionAssets.end())model=&found->second.model;
        }
        return model?FrontGripDistance(playerAnimation,player.model,*model):0.f;
    };
    runtime.sampleVehicleExitPosition=[this](const CGame& state,
        const std::vector<CTrafficActor>& cars,CVector& position) {
        CAnimationBlendState query;VehicleMatrix frame;std::string error;
        return SamplePlayerVehicleQueryPose(playerAnimation,player.model,state,cars,
            state.elapsed,query,frame,error,&position);
    };
    runtime.vehicleExitRootDelta=[this](int32_t id,int32_t group,float from,float to) {
        return playerAnimation.retailAnimationExtractedRootDelta(id,group,from,to);
    };
    runtime.playerRunStopDistance=[this](unsigned variant,float from,float to) {
        return playerAnimation.runStopDistance(variant,from,to);
    };
    environment.applyWantedLevel=[this](int32_t level) {
        SetGameWantedLevel(runtime,std::clamp(level,0,std::clamp(environment.maxWanted,0,6)));
        environment.wanted=runtime.wanted;
    };
    archive.bindScriptCollisionWorld(&environment);
    environment.buildingSwapHandle=[this](uint32_t hash,int32_t& handle,std::string& error) {
        if(!applyBuildingSwaps(error))return false;
        handle=-1;
        for(const auto& area:areas) {
            handle=BuildingSwapHandle(archive.nativeWorld(),area->buildingSwaps(),hash);
            if(handle>=0)break;
        }
        return true;
    };
    environment.buildingSwapBounds=[this](uint32_t hash,std::array<float,3>& center,float& radius) {
        for(const auto& area:areas)
            if(BuildingSwapBounds(archive.nativeWorld(),area->buildingSwaps(),hash,center,radius))
                return true;
        center={};radius=0;return false;
    };
    environment.particleCameraPosition = [this] {
        return std::array<float,3>{camera.eye.x,camera.eye.y,camera.eye.z};
    };
    environment.createScriptParticles = {};
    environment.createScriptParticles = [this](
        const std::vector<CScriptWorld::ScriptParticle>& particles,std::string& error) {
        return CreateScriptParticles(runtime,archive.unpackedBytes(),particles,error);
    };
    environment.createScriptExplosion = {};
    environment.createScriptExplosion = [this](CScriptWorld::ScriptExplosion& explosion,
        std::string& error) {
        return CreateGameExplosion(runtime,archive.nativeWorld(),vehicles,pedestrians,
            playerPosition,explosion,error);
    };
    environment.pedestrianPaths = &runtime.livePaths;
    environment.resolveObjectModel = [this](int32_t id) { if(id>=0)return id; uint32_t result=0; return archive.findModelIdByName(script.scriptObjectName(id),result)?int32_t(result):-1; };
    environment.setClosestObjectVisibility=[this](const std::array<float,3>& point,float radius,
        int32_t model,bool visible,std::string& error) {
        std::vector<CArchiveBrowser*> browsers;
        for(const auto& area:areas)browsers.push_back(area.get());
        return SetClosestNativeObjectVisibility(environment,archive,browsers,
            point,radius,model,visible,error);
    };
    environment.swapNearestBuilding=[this](const std::array<float,3>& point,float radius,
        int32_t oldModel,int32_t newModel,std::string& error) {
        error.clear();
        const int32_t source=environment.resolveObjectModel(oldModel);
        const int32_t replacement=environment.resolveObjectModel(newModel);
        if(source<0||replacement<0) {
            error="Could not replace the building because its model name was not found.";
            return false;
        }
        if(!std::isfinite(radius)||radius<0||
            !std::all_of(point.begin(),point.end(),[](float value) {return std::isfinite(value);})) {
            error="Could not replace the building because the search area is invalid.";
            return false;
        }
        const auto& instances=archive.nativeWorld().instances;
        if(instances.empty()) {
            error="Load the map before replacing buildings.";
            return false;
        }
        const CNativeCollisionInstance* nearest=nullptr;
        const double radiusSquared=double(radius)*radius;
        double distance=4*radiusSquared;
        for(const auto& instance:instances) {
            if((instance.poolHeader!=0x24&&instance.poolHeader!=0x28)||instance.modelId!=uint32_t(source))continue;
            const double x=double(instance.matrix[12])-point[0];
            const double y=double(instance.matrix[13])-point[1];
            const double z=double(instance.matrix[14])-point[2];
            const double candidate=x*x+y*y+z*z;
            if(x*x+y*y>=radiusSquared||candidate>=distance)continue;
            distance=candidate;
            nearest=&instance;
        }
        if(!nearest)return true;
        const uint64_t owner=(uint64_t(nearest->poolHeader)<<32)|nearest->poolIndex;
        if(!environment.buildingModelSwaps.count(owner)&&environment.buildingModelSwaps.size()>=80) {
            error="The game has reached its limit for replaced buildings.";
            return false;
        }
        CScriptWorld::BuildingModelSwap swap;
        swap.originalModel=nearest->originalModelId;
        swap.replacementModel=uint32_t(replacement);
        swap.position={nearest->matrix[12],nearest->matrix[13],nearest->matrix[14]};
        environment.buildingModelSwaps[owner]=swap;
        environment.buildingModelSwapsChanged=true;
        if(!applyBuildingSwaps(error))return false;
        if(swap.originalModel==swap.replacementModel)environment.buildingModelSwaps.erase(owner);
        return true;
    };
    environment.applyGarageDoorTransform=[this](const CScriptWorld::GarageDoor& door,
        const std::array<float,16>& matrix,std::string& error) {
        const auto& instances=archive.nativeWorld().instances;
        const auto instance=std::find_if(instances.begin(),instances.end(),[&](const auto& item) {
            return ((uint64_t(item.poolHeader)<<32)|item.poolIndex)==door.worldKey;
        });
        if(instance==instances.end()) {
            error="The garage door is no longer on the map.";
            return false;
        }
        const auto current=instance->matrix;
        if(current==matrix&&matrix==door.originalMatrix) {error.clear();return true;}
        const bool ferris=environment.ferrisWheel.wheelFound&&
            environment.ferrisWheel.worldKey==door.worldKey;
        std::vector<std::vector<CDynamicBinding>> bindings(areas.size());
        for(size_t index=0;index<areas.size();++index) {
            if(ferris||areas[index]->hasNativeScenery())continue;
            if(!FindDynamicPlacements(*areas[index],door.model,door.originalMatrix,
                bindings[index],error,&current))return false;
        }
        if(!archive.setNativeInstanceTransform(door.worldKey,matrix)) {
            error="Could not move the garage door collision shape.";
            return false;
        }
        for(size_t index=0;index<areas.size();++index) {
            if(ferris&&!ApplyVcsFerrisPlacements(*areas[index],matrix,error))return false;
            if(!ApplyDynamicTransform(*areas[index],bindings[index],matrix)) {
                error="Could not move the garage door model.";
                return false;
            }
            areas[index]->synchronizeNativeSceneryTransforms(archive.nativeWorld());
        }
        error.clear();
        return true;
    };
    environment.currentPlayerModel = [this]() -> int32_t {
        uint32_t model=0;
        return archive.findModelIdByName(std::filesystem::path(player.name).stem().u8string(),model)?int32_t(model):-1;
    };
    environment.residentPlayerModel = [this]() -> int32_t {
        if (!playerLoaded || player.model.previewPoints().empty() ||
            player.model.previewTriangles().empty()) return -1;
        if (player.pedStats.valid && player.pedStats.modelId <= uint32_t(INT32_MAX))
            return int32_t(player.pedStats.modelId);
        return environment.currentPlayerModel ? environment.currentPlayerModel() : -1;
    };
    environment.replaceCharacterSkin = [this](int32_t handle,const std::string& requested,
        bool dressed,std::string& error) {
        const bool isPlayer=handle==0;
        const auto character=environment.missionCharacters.find(handle);
        if(!isPlayer&&character==environment.missionCharacters.end()) {
            error="The character is missing, so their clothes cannot be changed.";return false;
        }
        int32_t model=isPlayer?0:character->second.model;
        std::string name=requested;
        {
            uint32_t namedModel=0;
            if(!dressed||!archive.findModelIdByName(name,namedModel)||namedModel>INT32_MAX) {
                error="Choose an available VCS character model before changing clothes.";return false;
            }
            model=int32_t(namedModel);
        }
        if(!dressed) {
            if(!ValidateSpecialModelAsset(archive,model,name,error))return false;
            if(isPlayer) {playerLoaded=false;playerPoints.clear();}
            else {character->second.removeFromWorld=true;missionBlends.erase(handle);}
            error.clear();return true;
        }
        CGameModel replacement;
        if(!LoadGameCharacterSkin(archive,model,name,replacement,error))return false;
        CAnimationBlendState blend;
        blend.walkSpeed=runtime.walkSpeed;blend.runSpeed=runtime.runSpeed;
        std::vector<CModelPoint> points;
        auto& animation=isPlayer?playerAnimation:pedestrianAnimation;
        if(!animation.sampleTree(replacement.model,ePedMotion::Idle,
            animationTime,blend,points,error))return false;
        if(isPlayer) {
            setPlayerAsset(std::move(replacement));playerBlend=std::move(blend);
            playerPoints=std::move(points);playerMotion=ePedMotion::Idle;
            playerAnimation.configureCombatDefinitions(runtime.weapons,&player.model);
            {
                runtime.playerStats=player.pedStats;
                runtime.armyFatigues=model==0;
            }
            playerLoaded=true;
        } else {
            {
                character->second.model=model;
                character->second.pedStats=replacement.pedStats;
                character->second.pedStat=replacement.pedStats.statIndex;
                character->second.animationGroup=replacement.pedStats.animationGroup;
            }
            missionAssets[model]=std::move(replacement);missionBlends[handle]=std::move(blend);
            character->second.removeFromWorld=false;
        }
        environment.residentModels.insert(model);
        error.clear();return true;
    };
    environment.empireBuildingHandle = [this](int32_t site) {
        const auto point=camera.initialized?camera.eye:playerPosition;
        return GetEmpireBuildingHandle(environment,site,point.x,point.y);
    };
    environment.validateSpecialModel = [this](int32_t model,const std::string& name,std::string& error) { return ValidateSpecialModelAsset(archive,model,name,error); };
    environment.characterSpeech = [this](int32_t handle,uint16_t event) {
        CSoundEvent sound(eSound::Damage);
        sound.nativeSpeech=event;
        sound.speaker=handle==0?-1:int(runtime.pedestrians.size())+handle;
        StampCharacterSoundEvent(runtime,sound);
        runtime.soundEvents.push_back(sound);
    };
    environment.requestCollision = [this](const std::array<float,3>& point,std::string& error) { return archive.ensureNativeCollision({point[0],point[1],point[2]},error); };
    environment.entityCollisionStreaming = [this](int32_t kind,int32_t handle,bool enabled) {
        std::array<float,3> position{};
        if(kind==1&&handle==0)position={environment.x,environment.y,environment.z};
        else if(kind==1) {
            const auto found=environment.missionCharacters.find(handle);
            if(found==environment.missionCharacters.end())return false;
            position={found->second.x,found->second.y,found->second.z};
        } else if(kind==2) {
            const auto found=environment.missionVehicles.find(handle);
            if(found==environment.missionVehicles.end()||found->second.deleted)return false;
            position={found->second.x,found->second.y,found->second.z};
        } else return false;
        std::string error;
        return !enabled||(environment.requestCollision&&environment.requestCollision(position,error));
    };
    environment.loadSceneCollision = environment.requestCollision;
    environment.loadScene = [this](const std::array<float,3>& point,std::string& error) {
        if(!applyBuildingSwaps(error))return false;
        if(!environment.requestCollision(point,error))return false;
        if(!preloadWorldScene) {error="reVCS is not ready to load a map section.";return false;}
        return preloadWorldScene(point,error);
    };
    environment.worldStreamingComplete = [this] {
        std::string error;
        if(!applyBuildingSwaps(error)) {fail(error);return false;}
        return !areas.empty()&&std::all_of(areas.begin(),areas.end(),[this](const auto& area) {return area->worldStreamingComplete(runtime.clockHour);});
    };
    environment.groundHeightAt = [this](const std::array<float,3>& point,float& height) {
        std::string error;
        if(!applyBuildingSwaps(error)) {fail(error);return false;}
        const float end = std::min(-1000.0f,point[2]-1000.0f);
        const float fraction=TraceNativeMapGround(archive.nativeWorld(),{point[0],point[1],point[2]},{point[0],point[1],end});
        if(fraction>=1)return false; height=point[2]+(end-point[2])*fraction;return true;
    };
    environment.nativeModelRadius = [this](int32_t model,float& radius) {
        CVector center;
        return ReadNativeModelSphere(archive.unpackedBytes(),archive.nativeWorld(),model,center,radius);
    };
    environment.nativeModelOriginOffset = [this](int32_t model,std::array<float,3>& offset) {
        auto definition=std::find_if(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
            [model](const auto& value){return value.modelId==uint32_t(model);});
        if(definition==runtime.modelDefinitions.end()) {
            CGameModel asset;
            std::string error;
            if(model<0||!LoadGameVehicle(archive,uint32_t(model),asset,error))return false;
            registerVehicleAsset(std::move(asset));
            definition=std::find_if(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
                [model](const auto& value){return value.modelId==uint32_t(model);});
        }
        return definition!=runtime.modelDefinitions.end()&&
            VcsHelicopterOriginOffset(*definition,offset);
    };
    environment.objectTouchingCharacter = [this](
        const CScriptWorld::Object& object, int32_t handle) {
        return ScriptCharacterTouchesObject(
            environment, object, handle, archive.nativeWorld().collisionModels);
    };
    environment.characterOriginOffset = [this](int32_t handle,float& offset) {
        int32_t model=-1;
        if(handle==0) {
            if (environment.modelIdByName) model = environment.modelIdByName(environment.playerOutfit);
        } else {
            const auto found=environment.missionCharacters.find(handle);
            if(found==environment.missionCharacters.end())return false;
            model=found->second.model;
        }
        return ReadNativeModelBaseOffset(archive.unpackedBytes(),archive.nativeWorld(),model,offset);
    };
    environment.characterHitSpheres = [this](int32_t handle,
        std::vector<CScriptWorld::CharacterHitSphere>& spheres) {
        spheres.clear();
        const auto character=environment.missionCharacters.find(handle);
        if(character==environment.missionCharacters.end())return false;
        const auto asset=missionAssets.find(character->second.model);
        const auto blend=missionBlends.find(handle);
        return asset!=missionAssets.end()&&VcsBoatDriverHitSpheres(environment,runtime,
            handle,asset->second.model,pedestrianAnimation,
            blend==missionBlends.end()?nullptr:&blend->second,spheres);
    };
    environment.characterWorldMatrix = [this](int32_t handle,std::array<float,16>& frame) {
        if(handle==0&&environment.inVehicle&&!environment.playerWarped&&runtime.occupiedVehicle>=0&&
            size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&
            size_t(runtime.occupiedVehicle)<vehicles.size()) {
            const auto& state=runtime.vehicles[size_t(runtime.occupiedVehicle)];
            if(state.nativeDefinition.vcsJetSki()) {
                if(runtime.vehicleAction!=eVehicleAction::None)return false;
                const auto& actor=vehicles[size_t(runtime.occupiedVehicle)];
                frame=VehicleOccupantFrame(state.nativeDefinition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
                    state.nativeDefinition.previewMinimumZ,state.suspension,state.bodyRoll-state.roadRoll,
                    state.bodyPitch+state.roadPitch,unsigned(runtime.playerVehicleSeat+1),actor.water,
                    state.craneCarried?&state.craneFrame:nullptr,VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
                return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
            }
        }
        const auto character=environment.missionCharacters.find(handle);
        if(handle==0||character==environment.missionCharacters.end()||
            character->second.attached||character->second.vehicle<0)
            return VcsCharacterEntityFrame(environment,handle,frame);
        const auto& ped=character->second;
        const auto car=environment.missionVehicles.find(ped.vehicle);
        const auto task=environment.characterVehicleTasks.find(handle);
        float originOffset=0;
        if(car==environment.missionVehicles.end()||car->second.deleted||
            (task!=environment.characterVehicleTasks.end()&&task->second.animating)||
            !environment.characterOriginOffset||!environment.characterOriginOffset(handle,originOffset)||
            !std::isfinite(originOffset))return false;
        const int slot=car->second.spawnedSlot;
        if(slot<0||size_t(slot)>=runtime.vehicles.size()||size_t(slot)>=vehicles.size())return false;
        if(runtime.vehicles[size_t(slot)].nativeDefinition.vcsJetSki()) {
            const auto& state=runtime.vehicles[size_t(slot)];const auto& actor=vehicles[size_t(slot)];
            frame=VehicleOccupantFrame(state.nativeDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
                state.nativeDefinition.previewMinimumZ,state.suspension,state.bodyRoll-state.roadRoll,
                state.bodyPitch+state.roadPitch,unsigned(ped.passengerSeat+1),actor.water,
                state.craneCarried?&state.craneFrame:nullptr,VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
            return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
        }
        auto asset=missionAssets.find(ped.model);
        std::string error;
        if(asset==missionAssets.end()) {
            size_t index=0;std::string name;
            const auto special=environment.specialModelNames.find(ped.model);
            if(special!=environment.specialModelNames.end())name=special->second;
            else if(!archive.findModelDirEntryByModelId(uint32_t(ped.model),index,name))return false;
            std::vector<CGameModel> loaded;
            if(!loadGameplayModels(name,loaded,error)||loaded.empty())return false;
            asset=missionAssets.emplace(ped.model,std::move(loaded.front())).first;
        }
        const auto& state=runtime.vehicles[size_t(slot)];
        const auto& traffic=vehicles[size_t(slot)];
        const auto& model=asset->second.model;
        if(std::none_of(model.armatureBones().begin(),model.armatureBones().end(),
            [](const auto& bone){return bone.boneId==1;}))return false;
        auto& blend=missionBlends[handle];
        auto options=pedestrianAnimation.vehicleAnimationOptions(state.nativeDefinition,&state.vcsJetSkiPose.sample,&runtime.vehiclePhysicsError);
        options.seatRelative=true;options.passenger=ped.passengerSeat>=0;
        options.rightHandSide=ped.passengerSeat>=0&&ped.passengerSeat%2==0;options.boat=traffic.water;
        SetDriverPose(options, state);options.elapsedSeconds=animationTime;
        options.transition=&blend.poseTransition;options.skinGeometry=false;
        CVehicleRootMotion root;
        std::vector<CModelPoint> points;
        if(!pedestrianAnimation.sampleVehicleAction(model,"sit",0,options,points,error,&root,
            &blend.boneFrames)||blend.boneFrames.size()!=model.armatureBones().size()||
            model.armatureBones().empty())return false;
        frame=VehicleOccupantFrame(state.nativeDefinition,
            {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
            state.nativeDefinition.previewMinimumZ,state.suspension,state.bodyRoll-state.roadRoll,
            state.bodyPitch+state.roadPitch,unsigned(ped.passengerSeat+1),traffic.water,
            state.craneCarried?&state.craneFrame:nullptr,VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
        const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(model));
        const auto pelvis=VehicleTransformPoint(orientation,{root.current.x,root.current.y,root.current.z});
        for(size_t row=0;row<3;++row)
            frame[12+row]-=frame[row]*pelvis[0]+frame[4+row]*pelvis[1]+frame[8+row]*pelvis[2];
        return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
    };
    environment.characterBoneMatrix = [this](int32_t handle,int32_t bone,std::array<float,16>& result) {
        if(bone<0)return false;
        const bool isPlayer=handle==0;
        const auto character=environment.missionCharacters.find(handle);
        if(!isPlayer&&character==environment.missionCharacters.end())return false;
        const CModelFile* model=&player.model;
        std::string error;
        if(!isPlayer) {
            const int32_t id=character->second.model;
            auto asset=missionAssets.find(id);
            if(asset==missionAssets.end()) {
                size_t index=0;std::string name;
                const auto special=environment.specialModelNames.find(id);
                if(special!=environment.specialModelNames.end())name=special->second;
                else if(!archive.findModelDirEntryByModelId(uint32_t(id),index,name))return false;
                std::vector<CGameModel> assets;
                if(!loadGameplayModels(name,assets,error)||assets.empty())return false;
                asset=missionAssets.emplace(id,std::move(assets.front())).first;
            }
            model=&asset->second.model;
        }
        auto& animation=isPlayer?playerAnimation:pedestrianAnimation;
        auto blend=isPlayer?playerBlend:missionBlends[handle];
        std::vector<CModelPoint> points;
        VehicleMatrix queryParent{};
        const bool vehicleQuery=isPlayer?
            SamplePlayerVehicleQueryPose(animation,*model,runtime,vehicles,animationTime,blend,queryParent,error):
            SampleMissionVehicleQueryPose(animation,*model,runtime,vehicles,handle,
                environment.gameMilliseconds,blend,queryParent,error);
        if(vehicleQuery) {
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(queryParent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        int slot=isPlayer?runtime.occupiedVehicle:-1;
        const int seat=isPlayer?runtime.playerVehicleSeat:character->second.passengerSeat;
        if(!isPlayer&&character->second.vehicle>=0&&!character->second.attached) {
            const auto car=environment.missionVehicles.find(character->second.vehicle);
            if(car!=environment.missionVehicles.end())slot=car->second.spawnedSlot;
        }
        if(isPlayer&&runtime.vehicleAction==eVehicleAction::Exit&&runtime.vehicleTransitionPrepared&&
            runtime.transitionVehicle>=0&&size_t(runtime.transitionVehicle)<runtime.vehicles.size()&&
            size_t(runtime.transitionVehicle)<vehicles.size()&&VcsHelicopterBailout(
                runtime.vehicles[size_t(runtime.transitionVehicle)].nativeDefinition,runtime.vehicleEntryVariant)) {
            const auto& state=runtime.vehicles[size_t(runtime.transitionVehicle)];
            const auto& traffic=vehicles[size_t(runtime.transitionVehicle)];
            auto options=animation.vehicleAnimationOptions(state.nativeDefinition,&state.vcsJetSkiPose.sample,&runtime.vehiclePhysicsError);
            options.variant=runtime.vehicleEntryVariant;options.rootMotion=true;options.skinGeometry=false;
            if(!animation.sampleVehicleAction(*model,"exit",runtime.vehiclePhase.fraction,options,
                points,error,nullptr,&blend.boneFrames))return false;
            VehicleMatrix parent;
            if(!VcsHelicopterBailoutFrame(state.nativeDefinition,
                {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,state.suspension,
                state.bodyRoll-state.roadRoll,state.bodyPitch+state.roadPitch,parent))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(parent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        if(slot>=0&&size_t(slot)<runtime.vehicles.size()&&size_t(slot)<vehicles.size()) {
            const auto& state=runtime.vehicles[size_t(slot)];
            const auto& traffic=vehicles[size_t(slot)];
            auto options=animation.vehicleAnimationOptions(state.nativeDefinition,&state.vcsJetSkiPose.sample,&runtime.vehiclePhysicsError);
            options.seatRelative=true;options.passenger=seat>=0;
            if (isPlayer) options.driveBySide = runtime.driveBySide;
            options.rightHandSide=seat>=0&&seat%2==0;options.boat=traffic.water;
            SetDriverPose(options, state);options.elapsedSeconds=animationTime;
            options.transition=&blend.poseTransition;options.skinGeometry=false;
            std::array<float,16> driveByFrame{};
            const bool driveBy=isPlayer&&runtime.equippedWeapon<runtime.weapons.size()&&
                PlayerSeatedDriveByVehicle(environment,runtime.weapons[runtime.equippedWeapon].nativeId,&driveByFrame);
            if(driveBy) {
                if(!animation.sampleSeatedDriveBy(*model,environment.occupiedMissionVehicle,seat,
                    SeatedDriveByLocalTarget(environment,driveByFrame,runtime.manualAimActive),
                    animationTime,blend,points,error,false))return false;
            } else if(!animation.sampleVehicleAction(*model,"sit",0,options,points,error,nullptr,&blend.boneFrames))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto parent=VehicleOccupantFrame(state.nativeDefinition,
                {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
                state.nativeDefinition.previewMinimumZ,state.suspension,state.bodyRoll-state.roadRoll,
                state.bodyPitch+state.roadPitch,unsigned(seat+1),traffic.water,
                state.craneCarried?&state.craneFrame:nullptr,VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            if(!ApplyScriptedPedLook(environment,vcs(),handle,*model,
                PedLookSeatFrame(*model,parent),{parent[12],parent[13],parent[14]},
                blend,points,error,false,true))return false;
            result=VehicleMatrixProduct(parent,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        if(isPlayer) {
            const auto association=environment.scriptedCharacterAnimations.find(handle);
            const auto airPose=VcsPlayerAirPose(runtime);
            const bool surfaceWaterPose=runtime.occupiedVehicle<0&&runtime.playerWater.active&&
                SampleSurfaceSwimmingPose(animation,*model,runtime.playerWater,
                    runtime.health>0,animationTime,blend,points,error,false);
            if(surfaceWaterPose) {
                // # Use the swimming pose for the bone positions.
            } else if(runtime.health>0&&(runtime.playerJetSkiFallActive||runtime.vehicleExitPose.active)) {
                if(!SamplePlayerVehicleExit(animation,*model,runtime,vehicles,archive.nativeWorld(),
                    playerPosition,playerHeading,animationTime,blend,points,error,false))return false;
            } else if(PlayerBulletReactionOwnsMovement(runtime)) {
                const auto& hit=runtime.playerBulletReaction;
                if(!animation.sampleRetailAnimationId(*model,hit.animation,hit.time(runtime.elapsed),points,error,0,
                    &blend.boneFrames,ePedMotion::Idle,-1,1,false,&blend.poseTransition,hit.blendRate()))return false;
            } else if(!environment.inVehicle&&airPose.animation<0&&
                (environment.playerCrouch.active||environment.playerCrouch.poseFade.present)) {
                if(!SampleCrouchPose(environment,runtime,handle,animation,*model,
                    blend,points,error,false))return false;
            } else if(association!=environment.scriptedCharacterAnimations.end()) {
                if(!animation.sampleScriptAnimation(*model,association->second.animation,association->second.group,
                    environment.characterAnimationTime(handle,0),association->second.weight,blend,points,error,false))return false;
            } else if(runtime.playerReaction.active()) {
                const auto pose=PlayerReactionPose(runtime.playerReaction);
                if(!animation.sampleScriptAnimation(*model,pose.animation,pose.group,pose.seconds,
                    1,blend,points,error,false))return false;
            } else if(airPose.animation>=0) {
                if(!SampleVcsAirPose(animation,*model,airPose,archive.nativeWorld(),
                    playerPosition,playerHeading,runtime.grounded,animationTime,blend,points,error,false))
                    return false;
            } else if(!turnBank.sampleLocomotion(runtime,animation,*model,playerMotion,animationTime,blend,points,error,false))return false;
            if(PlayerBulletReactionActive(runtime)&&!animation.layerHitReaction(*model,
                runtime.playerBulletReaction,runtime.elapsed,blend,points,error,false))return false;
        } else {
            const auto fall=environment.vcsPedFalls.find(handle);
            const auto combat=runtime.missionCombat.find(handle);
            const auto terminalPose=character->second.health<=0&&combat!=runtime.missionCombat.end()?
                combat->second.pairedDeathPose:CPlayerReactionPose{};
            const auto pairedPose=HeldVictimPose(runtime,eReactionTargetKind::Mission,
                handle,uint32_t(character->second.model),terminalPose);
            if(pairedPose.animation>=0) {
                blend.upperActive=false;blend.weaponAimBlend=0;blend.weaponAiming=false;
                if(!animation.sampleScriptAnimation(*model,pairedPose.animation,pairedPose.group,
                    pairedPose.seconds,1,blend,points,error,false))return false;
            } else if(character->second.alive&&character->second.health>0&&fall!=environment.vcsPedFalls.end()&&
                VehicleFallSupported(fall->second,vcs())) {
                if(!SampleVehicleFall(animation,*model,runtime,vehicles,fall->second,archive.nativeWorld(),
                    {character->second.x,character->second.y,character->second.z},character->second.heading+90,
                    animationTime,blend,points,error,false))return false;
            } else if(!sampleMissionCharacter(handle,points,error,false,blend))return false;
        }
        if((isPlayer?environment.activeVcsCharacterAttachment(0):character->second.attached)) {
            std::array<float,16> root{};
            if(!VcsCharacterEntityFrame(environment,handle,root))return false;
            const auto& bones=model->armatureBones();
            const auto node=std::find_if(bones.begin(),bones.end(),
                [bone](const auto& value){return value.boneId==uint32_t(bone);});
            if(node==bones.end()||blend.boneFrames.size()!=bones.size())return false;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(*model));
            result=VehicleMatrixProduct(root,VehicleMatrixProduct(
                orientation,blend.boneFrames[size_t(node-bones.begin())]));
            return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
        }
        const CVector position=isPlayer?playerPosition:
            CVector{character->second.x,character->second.y,character->second.z};
        if(isPlayer&&!ApplyStandingPedLook(environment,vcs(),handle,*model,
            position,playerHeading,blend,points,error,false))return false;
        return PoseBoneWorldFrame(*model,blend.boneFrames,uint32_t(bone),position,
            isPlayer?playerHeading:character->second.heading+90,1.8f,result);
    };
    environment.setPlayerClipAmmunition = [this](int32_t ammunition) {
        if(ammunition<0)return false;
        std::string error;
        if(!ApplyMissionWeapons(runtime,environment,error))return false;
        const size_t weapon=runtime.equippedWeapon;
        if(weapon>=runtime.inventory.size())return false;
        runtime.inventory[weapon].magazine=ammunition;
        return true;
    };
    environment.vehicleAttachmentFrame = [this](int32_t handle,std::array<float,16>& frame) {
        const auto found=environment.missionVehicles.find(handle);
        if(found==environment.missionVehicles.end()||found->second.deleted||found->second.model<0)return false;
        const auto& car=found->second;
        auto definition=std::find_if(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
            [&](const auto& value){return value.modelId==uint32_t(car.model);});
        if(definition==runtime.modelDefinitions.end()) {
            CGameModel asset;
            std::string error;
            if(!LoadGameVehicle(archive,uint32_t(car.model),asset,error))return false;
            registerVehicleAsset(std::move(asset));
            definition=std::find_if(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
                [&](const auto& value){return value.modelId==uint32_t(car.model);});
        }
        if(definition==runtime.modelDefinitions.end())return false;
        std::array<float,3> position{car.x,car.y,car.z};
        float yaw=car.heading+90,suspension=0,roll=car.rotation[0],pitch=car.rotation[1];
        const int32_t slot=car.spawnedSlot;
        if(slot>=0&&size_t(slot)<vehicles.size()&&size_t(slot)<runtime.vehicles.size()&&
            runtime.vehicles[size_t(slot)].scriptHandle==handle) {
            const auto& actor=vehicles[size_t(slot)];
            const auto& vehicle=runtime.vehicles[size_t(slot)];
            if(vehicle.craneCarried) {frame=vehicle.craneFrame;return true;}
            if(!car.movedByScript)position={actor.position.x,actor.position.y,actor.position.z};
            if(!car.headingChangedByScript)yaw=actor.yaw;
            suspension=vehicle.suspension;
            if(!car.rotationChangedByScript) {
                roll=vehicle.bodyRoll-vehicle.roadRoll;
                pitch=vehicle.bodyPitch+vehicle.roadPitch;
            }
        }
        frame=VehicleMatrixProduct(VehicleMeshFrame(*definition,position,yaw,
            definition->previewMinimumZ,suspension,roll,pitch,definition->domain==eVehicleDomain::Water),
            definition->previewRoot);
        return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
    };
    environment.vehicleNativeType = [this](int32_t handle) {const auto it=environment.missionVehicles.find(handle);return it==environment.missionVehicles.end()?-1:DecodeVehicleDefinition(archive.unpackedBytes(),uint32_t(it->second.model),vcs()).nativeType;};
    environment.vehicleOnScreen = [this](int32_t handle) -> int32_t {
        const auto found=environment.missionVehicles.find(handle);
        if(found==environment.missionVehicles.end()||found->second.deleted||!environment.sphereOnScreen)return -1;
        CVector local{};
        float radius=0;
        std::array<float,16> matrix{};
        if(!ReadNativeModelSphere(archive.unpackedBytes(),archive.nativeWorld(),found->second.model,local,radius)||
            !environment.vehicleWorldMatrix||!environment.vehicleWorldMatrix(handle,matrix))return -1;
        return environment.sphereOnScreen({matrix[12]+matrix[0]*local.x+matrix[4]*local.y+matrix[8]*local.z,
            matrix[13]+matrix[1]*local.x+matrix[5]*local.y+matrix[9]*local.z,
            matrix[14]+matrix[2]*local.x+matrix[6]*local.y+matrix[10]*local.z},radius)?1:0;
    };
    // # Use the default view until the first frame.
    const auto nativeCameraView = [this] {
        const bool psp = archive.isPsp();
        return VcsPortableCameraView(*this,psp ? 480 : 640,psp ? 272 : 480,
            eAspectRatio::Auto,CSkyState{}.worldFarClip);
    };
    environment.sphereOnScreen = [nativeCameraView](const std::array<float,3>& point,float radius) {
        return nativeCameraView().sphereVisible(point,radius);
    };
    environment.screenCoordinates = [nativeCameraView](const std::array<float,3>& point,
        std::array<float,2>& screen) {
        return nativeCameraView().screenPosition(point,screen);
    };
    environment.characterOnScreen = [this](int32_t handle) -> int32_t {
        if(!environment.sphereOnScreen)return -1;
        int32_t model=-1;
        float x=environment.x,y=environment.y,z=environment.z,heading=environment.heading;
        if(handle==0) {
            if(environment.modelIdByName)model=environment.modelIdByName(environment.playerOutfit);
        } else {
            const auto found=environment.missionCharacters.find(handle);
            if(found==environment.missionCharacters.end())return -1;
            const auto& character=found->second;
            model=character.model;x=character.x;y=character.y;z=character.z;heading=character.heading;
        }
        CVector local{};
        float radius=0;
        if(!ReadNativeModelSphere(archive.unpackedBytes(),archive.nativeWorld(),model,local,radius))return -1;
        return VcsCharacterSphereOnScreen(environment,handle,{local.x,local.y,local.z},radius);
    };
    environment.objectOnScreen = [this](const CScriptWorld::Object& object) {
        if(!environment.sphereOnScreen)return false;
        CVector local{};
        float radius=0;
        const int32_t model=object.model<0&&environment.resolveObjectModel?
            environment.resolveObjectModel(object.model):object.model;
        if(!ReadNativeModelSphere(archive.unpackedBytes(),archive.nativeWorld(),model,local,radius))return false;
        const auto matrix=ScriptObjectMatrix(object.x,object.y,object.z,
            object.rotationX,object.rotationY,object.heading);
        return environment.sphereOnScreen({matrix[12]+matrix[0]*local.x+matrix[4]*local.y+matrix[8]*local.z,
            matrix[13]+matrix[1]*local.x+matrix[5]*local.y+matrix[9]*local.z,
            matrix[14]+matrix[2]*local.x+matrix[6]*local.y+matrix[10]*local.z},radius);
    };
    environment.vehicleHandlingClass = [this](int32_t handle) -> int32_t {
        const auto found=environment.missionVehicles.find(handle);
        if(found==environment.missionVehicles.end()||found->second.deleted)return -1;
        const auto definition=DecodeVehicleDefinition(archive.unpackedBytes(),uint32_t(found->second.model),vcs());
        if(!definition.hasNativeHandling)return -1;
        const uint32_t flags=definition.modelFlags;
        return flags&0x01000000u?2:flags&0x02000000u?3:flags&0x04000000u?5:flags&0x08000000u?4:1;
    };
    environment.vehicleOrientationAndSpeed = [this](int32_t handle) {
        const auto found=environment.missionVehicles.find(handle);
        if(found==environment.missionVehicles.end()||found->second.deleted)return std::array<float,3>{1,0,0};
        const int slot=found->second.spawnedSlot;
        if(slot<0||size_t(slot)>=vehicles.size()||size_t(slot)>=runtime.vehicles.size())return std::array<float,3>{1,0,0};
        const auto& vehicle=runtime.vehicles[size_t(slot)];
        if(vehicle.scriptHandle!=handle)return std::array<float,3>{1,0,0};
        const float up=std::cos((vehicle.bodyRoll-vehicle.roadRoll)*radians)*std::cos((vehicle.bodyPitch+vehicle.roadPitch)*radians);
        return std::array<float,3>{up,std::hypot(vehicle.speed,vehicle.lateralSpeed,vehicle.verticalSpeed)/50.0f,
            std::hypot(vehicle.yawVelocity,vehicle.springRollVelocity,vehicle.springPitchVelocity)/50.0f};
    };
    environment.vehicleIsBoat = [this](int32_t handle) {return environment.vehicleNativeType(handle)==1;};
    environment.configureCarMission = [this](int32_t handle,int32_t mission,std::string& error) {
        const auto car=environment.missionVehicles.find(handle);
        if(car==environment.missionVehicles.end()||car->second.deleted||car->second.model<0) {
            error="The mission vehicle is missing or has been deleted.";return false;
        }
        const CVehicleDefinition* definition=nullptr;
        for(const auto& candidate:runtime.modelDefinitions)
            if(candidate.modelId==uint32_t(car->second.model)) {definition=&candidate;break;}
        if(!definition) {
            CGameModel asset;
            if(!LoadGameVehicle(archive,uint32_t(car->second.model),asset,error))return false;
            registerVehicleAsset(std::move(asset));
            definition=&runtime.modelDefinitions.back();
        }
        if(mission==14) {
            if(definition->nativeType!=1||!definition->hasNativeHandling||
                !definition->hasNativeBoatHandling||!definition->collision) {
                error="The boat settings or collision shape are missing, so it cannot be controlled.";
                return false;
            }
            error.clear();return true;
        }
        if(definition->domain!=eVehicleDomain::Road&&definition->domain!=eVehicleDomain::Water) {
            error="reVCS does not support this vehicle type for mission driving yet.";return false;
        }
        if(mission==1) {
            CTrafficActor route;
            route.vehicle=true;route.water=definition->domain!=eVehicleDomain::Road;
            route.position={car->second.x,car->second.y,car->second.z};route.yaw=car->second.heading+90;
            if(!JoinMissionCarWithRoad(archive.nativeWorld().paths,route)) {
                error="The vehicle could not find a connected route to follow.";return false;
            }
        }
        error.clear();return true;
    };
    environment.prepareCharacterVehicleTask = [this](int32_t handle,CScriptWorld::CharacterVehicleTask& task,std::string& error) {
        if(!PrepareVehicleTask(environment,runtime,archive.nativeWorld(),vehicles,handle,task,
            [this](const std::string& action,const CVehicleDefinition& definition,bool right,int32_t seat) {
                auto options=pedestrianAnimation.vehicleAnimationOptions(definition);
                options.rightHandSide=right;options.passenger=seat>=0;options.rearDoor=seat>=1;
                return pedestrianAnimation.vehicleActionDuration(action,options,true);
            },error,
            [this](const CVehicleDefinition& definition,std::array<float,3>& root) {
                const auto options=pedestrianAnimation.vehicleAnimationOptions(definition);
                return ReadVcsVehicleEntryRoot(archive.unpackedBytes(),options.animationGroup,root);
            }))return false;
        const auto car=environment.missionVehicles.find(task.vehicle);
        const auto ped=environment.missionCharacters.find(handle);
        if(car==environment.missionVehicles.end()||ped==environment.missionCharacters.end()) {
            error="The character or vehicle is missing.";return false;
        }
        auto asset=missionAssets.find(ped->second.model);
        if(asset==missionAssets.end()) {
            size_t index=0;std::string name;
            const auto special=environment.specialModelNames.find(ped->second.model);
            if(special!=environment.specialModelNames.end())name=special->second;
            else if(!archive.findModelDirEntryByModelId(uint32_t(ped->second.model),index,name)) {
                error="The character model was not found in the game file list.";return false;
            }
            std::vector<CGameModel> loaded;
            if(!loadGameplayModels(name,loaded,error)||loaded.empty()) {
                if(error.empty())error="The character model is unavailable.";
                return false;
            }
            asset=missionAssets.emplace(ped->second.model,std::move(loaded.front())).first;
        }
        const auto definition=std::find_if(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
            [&](const auto& vehicle) {return vehicle.modelId==uint32_t(car->second.model);});
        if(definition==runtime.modelDefinitions.end()) {
            error="The settings needed to enter or leave this vehicle are unavailable.";return false;
        }
        return VerifyScriptVehicleTaskAnimations(pedestrianAnimation,
            asset->second.model,task,*definition,error);
    };
    environment.updateVehicleTaskDoor = [this](int32_t handle,int32_t seat,unsigned phase,float seconds) {
        const auto found=environment.missionVehicles.find(handle);if(found==environment.missionVehicles.end())return;
        const int slot=found->second.spawnedSlot;if(slot<0||size_t(slot)>=vehicles.size())return;
        bool right=seat>=0&&seat%2==0;
        bool quick=false;
        for(const auto& entry:environment.characterVehicleTasks)
            if(entry.second.vehicle==handle&&entry.second.seat==seat&&entry.second.animating) {
                right=entry.second.rightHandSide;quick=entry.second.quickJack;break;
            }
        UpdateGameVehicleDoor(runtime,size_t(slot),vehicles[size_t(slot)].position,
            seat<0?0u:unsigned(seat+1),right,eVehiclePhase(phase),seconds,quick);
    };
    environment.queueVehicleCarjackSpeech = [this](int32_t speaker,const std::array<float,3>& position,bool victim) {
        const int runtimeSpeaker=speaker==0?-1:int(runtime.pedestrians.size())+speaker;
        QueueCarjackSpeech(runtime,runtimeSpeaker,{position[0],position[1],position[2]},victim);
    };
    environment.queueVehicleCarjackImpact = [this](int32_t speaker,const std::array<float,3>& position,bool kick) {
        const int runtimeSpeaker=speaker==0?-1:int(runtime.pedestrians.size())+speaker;
        QueueVehicleCarjackImpact(runtime,{position[0],position[1],position[2]},kick,runtimeSpeaker);
    };
    environment.acquireVehicleDriver = [this](int32_t handle)->int32_t {
        const auto found=environment.missionVehicles.find(handle);
        if(found==environment.missionVehicles.end()||found->second.deleted)return -2;
        auto& car=found->second;
        if(car.driver>=0)return car.driver;
        if(environment.inVehicle&&environment.occupiedMissionVehicle==handle&&environment.playerPassengerSeat<0)
            return 0;
        if(car.spawnedSlot<0||size_t(car.spawnedSlot)>=runtime.vehicles.size()||
            size_t(car.spawnedSlot)>=vehicles.size())return -1;
        const size_t slot=size_t(car.spawnedSlot);auto& vehicle=runtime.vehicles[slot];
        if(vehicle.scriptHandle!=handle)return -2;
        if(!vehicle.hasDriver)return -1;
        const int32_t driver=PromoteCarjackDriver(runtime,slot,vehicles[slot],{car.x,car.y,car.z});
        if(driver<0)return -2;
        car.driver=driver;vehicle.missionDriver=true;
        return driver;
    };
    environment.removeVehicleDriver = [this](int32_t handle,const std::array<float,3>& door) {
        RemoveScriptCarjackDriver(runtime,vehicles,handle,door,playerPosition,playerHeading);
    };
    environment.characterInWater = [this](int32_t handle) {
        if(handle==0)return runtime.playerWater.active;
        const auto found=environment.missionCharacters.find(handle);
        if(found==environment.missionCharacters.end())return false;
        const auto& ped=found->second;
        if(ped.vehicle>=0&&!ped.attached&&environment.vehicleInWater)
            return environment.vehicleInWater(ped.vehicle);
        float height=0;
        return NativeWaterHeight(archive.nativeWorld(),ped.x,ped.y,height)&&ped.z<height;
    };
    environment.createScriptExplosion = [this](CScriptWorld::ScriptExplosion& explosion,
        std::string& error) {
        return CreateGameExplosion(runtime,archive.nativeWorld(),vehicles,pedestrians,
            playerPosition,explosion,error);
    };
    environment.prepareCredits = [this](int32_t group,
        std::vector<CScriptWorld::CreditsLine>& lines,std::string& error) {
        if(!prepareCredits) {error="The font needed to display the credits is unavailable.";return false;}
        return prepareCredits(group,lines,error);
    };
    environment.currentRadioChannel = [this] {
        if (OccupiedVehicleUsesPoliceRadio(runtime)) return PoliceRadioChannel(vcs());
        return currentRadioChannel ? currentRadioChannel() : 9;
    };
    environment.currentRadioChannelPosition = [this](int32_t channel) {
        return currentRadioChannelPosition ? currentRadioChannelPosition(channel) : 0;
    };
    environment.musicStreamPlaying = [this](int32_t stream) {return musicStreamPlaying&&musicStreamPlaying(stream);};
    environment.musicStreamPositionMilliseconds = [this]() {
        return musicStreamPositionMilliseconds?musicStreamPositionMilliseconds():uint64_t(0);
    };
    environment.playMissionPassedTune = [this](int32_t stream,bool looping,std::string& error) {
        if (!playMissionTune) { error="The audio player is not ready to play mission music."; return false; }
        return playMissionTune(stream,looping,error);
    };
    environment.stopMissionPassedTune = [this] {if (stopMissionTune) stopMissionTune();};
    environment.activeCameraVectors = [this](std::array<float,3>& eye,std::array<float,3>& target) {
        if(environment.camera.active&&!camera.initialized) {
            eye={environment.camera.x,environment.camera.y,environment.camera.z};
            target={environment.camera.targetX,environment.camera.targetY,environment.camera.targetZ};
        } else {
            eye={camera.eye.x,camera.eye.y,camera.eye.z};
            target={camera.target.x,camera.target.y,camera.target.z};
        }
        return true;
    };
    environment.activeBulletCameraFrame = [this](CVcsBulletCameraFrame& frame) {
        std::array<float,3> eye{},target{};
        if(!environment.activeCameraVectors||!environment.activeCameraVectors(eye,target))return false;
        std::array<float,3> up{0,0,1};
        if(environment.camera.active)
            up={environment.camera.upX,environment.camera.upY,1.0f+environment.camera.upZ};
        else if(camera.vehicleCameraActive)
            up={camera.vehicleUp.x,camera.vehicleUp.y,camera.vehicleUp.z};
        return VcsBulletCameraFrame(eye,target,up,
            environment.camera.active?environment.camera.roll:0.0f,frame);
    };
    environment.activeVehicleCameraClass = [this] {
        const int slot=runtime.occupiedVehicle;
        if(slot<0||size_t(slot)>=runtime.vehicles.size())return -1;
        const auto& definition=runtime.vehicles[size_t(slot)].nativeDefinition;
        const uint32_t flags=definition.modelFlags;
        if(flags&0x01000000u)return 2;
        if(flags&0x02000000u)return 3;
        if(flags&0x04000000u)return 5;
        return flags&0x08000000u?4:1;
    };
    environment.activeCameraMode = [this] {
        if(environment.camera.active)return environment.cameraFocus.kind?environment.cameraFocus.mode:int32_t(15);
        if(camera.manualAimActive)return camera.manualAimMode;
        if(runtime.occupiedVehicle<0)return int32_t(4);
        if(camera.vehicleCameraActive&&environment.cameraVehicleZoom==0)return int32_t(16);
        if(camera.vehicleCameraActive&&camera.vehicleMode==5) {
            const int mode=camera.vehicleController.cinematicMode;
            if(mode==0)return int32_t(14);
            if(mode==1||mode==2||mode==3||mode==5)return int32_t(15);
        }
        return int32_t(18);
    };
    const auto objectCollision = [this](int32_t handle,const std::array<float,3>& position,
        const std::array<float,16>* fromFrame,const std::array<float,16>* toFrame) -> int {
        const auto found=std::find_if(environment.objects.begin(),environment.objects.end(),[&](const auto& item){return item.handle==handle;});
        if(found==environment.objects.end())return -1;
        const auto& models=archive.nativeWorld().collisionModels;const auto bounds=models.find(uint32_t(found->model));if(bounds==models.end())return -1;
        CScriptObjectBox moving{bounds->second.minimum,bounds->second.maximum,{position[0],position[1],position[2]},found->heading,found->rotationX,found->rotationY};
        auto original=moving;
        original.position={found->x,found->y,found->z};
        if(fromFrame&&toFrame&&
            (!ScriptObjectBoxFromFrame(bounds->second.minimum,bounds->second.maximum,*fromFrame,original)||
             !ScriptObjectBoxFromFrame(bounds->second.minimum,bounds->second.maximum,*toFrame,moving)))return 1;
        const auto overlap=[&](int32_t model,CVector p,float heading,bool ped) {
            const auto box=models.find(uint32_t(model));
            CScriptObjectBox other;
            if(box!=models.end())other={box->second.minimum,box->second.maximum,p,heading};
            else if(ped)other={{-.35f,-.35f,0},{.35f,.35f,1.8f},p,heading};
            else return false;
            const bool noRotation=std::all_of(found->rotationVelocity.begin(),found->rotationVelocity.end(),
                [](float value){return value==0.0f;});
            if(ped&&found->dynamic&&((fromFrame&&toFrame)||noRotation)) {
                if(ScriptBoxesOverlap(original,other))
                    return !ScriptBoxesSeparating(original,moving,other);
            }
            return ScriptBoxesOverlap(moving,other);
        };
        std::optional<CScriptVehicleContactQuery> vehicleContacts;
        const auto recordVehicle=[&](int32_t handle) {
            if(found->recordsCollisions) {
                found->collided=true;
                if(handle>=0&&found->collidedVehicles.size()<6&&
                    std::find(found->collidedVehicles.begin(),found->collidedVehicles.end(),handle)==found->collidedVehicles.end())
                    found->collidedVehicles.push_back(handle);
            }
            return 1;
        };
        for(size_t slot=0;slot<vehicles.size()&&slot<runtime.vehicles.size();++slot) {
            const auto& vehicle=runtime.vehicles[slot];
            const auto& actor=vehicles[slot];
            if(!vehicle.collisionEnabled||(found->ignoredVehicle>=0&&vehicle.scriptHandle==found->ignoredVehicle))continue;
            bool overlapsVehicle;
            if (found->dynamic && vehicle.nativeDefinition.collision) {
                if (!vehicleContacts) vehicleContacts.emplace(*found,position,bounds->second);
                overlapsVehicle = vehicleContacts->touches(vehicle,actor);
            } else if (models.count(vehicle.nativeDefinition.modelId)) {
                overlapsVehicle = overlap(int32_t(vehicle.nativeDefinition.modelId),actor.position,actor.yaw-90,false);
            } else {
                overlapsVehicle = ScriptBoxesOverlap(moving,{{-vehicle.halfWidth,-vehicle.halfLength,0},
                    {vehicle.halfWidth,vehicle.halfLength,vehicle.bodyHeight},actor.position,actor.yaw-90});
            }
            const auto& impactSweep=vehicle.pedestrianSweep;
            const uint64_t impactIdentity=impactSweep.model==vehicle.nativeDefinition.modelId?
                impactSweep.identity:0;
            if(IgnoreSeparatingImpactVehicle(*found,int32_t(slot),impactIdentity,overlapsVehicle))continue;
            if(overlapsVehicle)return recordVehicle(vehicle.scriptHandle);
        }
        for(const auto& entry:environment.missionVehicles) {
            const auto& vehicle=entry.second;
            if(!vehicle.deleted&&vehicle.collisionEnabled&&vehicle.spawnedSlot<0&&
                entry.first!=found->ignoredVehicle&&overlap(vehicle.model,
                    {vehicle.x,vehicle.y,vehicle.z},vehicle.heading,false))return recordVehicle(entry.first);
        }
        if(!environment.inVehicle&&overlap(-1,playerPosition,playerHeading-90,true))return 1;
        for(size_t slot=0;slot<pedestrians.size()&&slot<runtime.pedestrians.size();++slot) {
            const auto& pedestrian=runtime.pedestrians[slot];
            if(pedestrian.renderAlpha==0||pedestrian.scriptHandle>=0)continue;
            const auto& actor=pedestrians[slot];
            const int32_t model=pedestrian.stats.valid?int32_t(pedestrian.stats.modelId):-1;
            if(overlap(model,actor.position,actor.yaw-90,true))return 1;
        }
        for(const auto& entry:environment.missionCharacters)if(entry.second.vehicle<0&&!entry.second.attached&&overlap(entry.second.model,{entry.second.x,entry.second.y,entry.second.z},entry.second.heading,true))return 1;
        return VcsScriptObjectContact(environment,models,*found,position)?1:0;
    };
    environment.objectSlideCollision=[objectCollision](int32_t handle,const std::array<float,3>& position) {
        return objectCollision(handle,position,nullptr,nullptr);
    };
    environment.objectPhysicalCollision=[objectCollision](int32_t handle,const std::array<float,16>& from,
        const std::array<float,16>& to) {
        return objectCollision(handle,{to[12],to[13],to[14]},&from,&to);
    };
    environment.clearAmbientArea = [this](const std::array<float,6>& bounds,bool cars) {ClearMissionArea(runtime,vehicles,pedestrians,environment,bounds,cars);};
    environment.randomCharacterModel = [this](int32_t vehicle,int32_t& model,int32_t& type) {
        int32_t vehicleModel = -1;
        int32_t vehicleClass = -1;
        if (vehicle >= 0) {
            const auto found = environment.missionVehicles.find(vehicle);
            if (found == environment.missionVehicles.end() || found->second.deleted) return false;
            vehicleModel = int16_t(uint16_t(found->second.model));
            switch (vehicleModel) {
            case 183: case 191: case 193: case 194: case 204: case 207:
            case 218: case 219: case 226: case 227: case 234: case 246:
            case 261: case -959: case -937:
                return false;
            default:
                break;
            }
            for (const auto& gang : environment.gangs)
                if (gang.carModel > 0 && gang.carModel == vehicleModel) return false;
            const auto definition = DecodeVehicleDefinition(
                archive.unpackedBytes(), uint32_t(found->second.model), vcs());
            if (definition.domain != eVehicleDomain::Road ||
                definition.vehicleClass < 0 || definition.vehicleClass >= 32) return false;
            vehicleClass = definition.vehicleClass;
        }
        std::vector<const CGameModel*> candidates;
        for (const auto& asset : pedestrianAssets) {
            const auto& stats = asset.pedStats;
            if (!stats.valid || (stats.pedType != 4 && stats.pedType != 5) ||
                ServicePedestrianRole(asset.name,vcs(),asset.pedStats) != eServiceRole::Civilian ||
                !CivilianPedestrianModelAllowed(runtime.pedestrianGroups,stats.modelId)) continue;
            if (vehicleClass >= 0 &&
                (!(stats.vehicleClassMask & (1u << vehicleClass)) ||
                 ((vehicleModel == 231 || vehicleModel == 232) && stats.pedType == 5))) continue;
            candidates.push_back(&asset);
        }
        if (candidates.empty()) return false;
        const size_t chosen = size_t(environment.nextNativeRandom()) % candidates.size();
        model = int32_t(candidates[chosen]->pedStats.modelId);
        type = candidates[chosen]->pedStats.pedType;
        return true;
    };
    revcs::bindScriptHost({
        environment, runtime, archive, vcs(), mission, program, cutscene,
        vehicles, pedestrians, missionAssets, playerAnimation, pedestrianAnimation,
        playerBlend, pedestrianBlends, missionBlends
    });
}

void CLinuxSession::tick(float seconds,const CPadState& input,
    const CCameraInput& rawCameraInput,bool jump,bool interact,
    bool aimHeld,bool fireHeld,bool reloadPressed,const std::array<int16_t,20>* padInput,uint8_t pspShoulders) {
    CSimulationTimer timer(TracedSimulation);
    const auto lastVisibleCamera=camera;
    auto cameraInput=rawCameraInput;
    if(rawCameraInput.suspended)CancelIdleCamera(camera,playerPosition);
    if(!running||ScmDebugger.paused) {
        CancelIdleCamera(camera,playerPosition);
        return;
    }
    if(paused) {
        CancelIdleCamera(camera,playerPosition);
        runtime.playerReaction.clearAction();
        runtime.pcGrabHeld=false;runtime.pcCancelAim=true;
        runtime.pcGrabCharge=false;runtime.pcGrabQuickStrike=false;runtime.pcGrabBodyStrike=false;
        ClearGameTarget(runtime);
        camera.aimLocked = false;
        runtime.manualAimActive = camera.manualAimActive = false;
        runtime.freeAimActive = camera.freeAimActive = false;
        runtime.manualAimMode = camera.manualAimMode = 0;
        return;
    }
    seconds=std::clamp(seconds,0.0f,.1f);
    if(seconds<=0) {
        return;
    }
    const int driveBySide = runtime.occupiedVehicle >= 0 && !paused && !rawCameraInput.suspended &&
        environment.control && environment.cameraControlEnabled && !environment.camera.active &&
        !environment.cutscene.playing && environment.remoteVehicle < 0 && environment.remoteControl.vehicle < 0
        ? std::clamp(input.driveBySide, -1, 1) : 0;
    std::array<int16_t,20> derivedPad{};
    if(!padInput) {
        const bool motorcycle=ControlledVehicleIsMotorcycle(runtime);
        const auto pedals=input.vehiclePedalPressures();
        derivedPad[0]=int16_t(128*(int(input.right)-int(input.left)));
        derivedPad[1]=motorcycle?int16_t(-128*std::clamp(input.bikeLean,-1.0f,1.0f)):
            int16_t(128*(int(input.backward)-int(input.forward)));
        derivedPad[2]=int16_t(128*(int(cameraInput.right)-int(cameraInput.left)));
        derivedPad[3]=int16_t(128*(int(cameraInput.down)-int(cameraInput.up)));
        derivedPad[4]=(pspShoulders&1)?255:0;
        derivedPad[5]=driveBySide<0?255:0;
        derivedPad[6]=aimHeld||cameraInput.freeAim||(pspShoulders&2)?255:0;
        derivedPad[7]=driveBySide>0?255:0;
        derivedPad[14]=motorcycle?int16_t(pedals[1]):(runtime.occupiedVehicle>=0?input.backward:jump)?255:0;
        derivedPad[15]=interact?255:0;
        derivedPad[16]=motorcycle?int16_t(pedals[0]):(runtime.occupiedVehicle>=0?input.forward:input.sprinting)?255:0;
        derivedPad[17]=fireHeld?255:0;
        padInput=&derivedPad;
    }
    if(archive.isPsp()) {
        environment.padLookInverted=pspPreferences.invertLook;
        environment.controllerMode=uint16_t(pspPreferences.controllerMode());
        if(pspPreferences.invertLook) {
            std::swap(cameraInput.up,cameraInput.down);
            cameraInput.pitchDelta=-cameraInput.pitchDelta;
        }
    }
    PublishMissionPad(environment,*padInput);
    UpdateAdrenaline(runtime);
    const revcs::Scripts scripts{environment, mission, program, script, runtime, vcs()};
    const uint32_t elapsed = scripts.advanceClock(seconds, millisecondRemainder);
    // # Update vehicle positions before the scripts run.
    timer.switchTo(&CSimulationStages::missionHost);
    for(auto& entry:environment.missionVehicles) {
        auto& state=entry.second;const int slot=state.spawnedSlot;
        if(slot<0||size_t(slot)>=vehicles.size()||runtime.vehicles[size_t(slot)].scriptHandle!=entry.first)continue;
        auto& vehicle=runtime.vehicles[size_t(slot)];const auto& actor=vehicles[size_t(slot)];
        CaptureMissionVehicleOverrides(vehicle,actor,environment,entry.first);
        if(!state.movedByScript) {state.x=actor.position.x;state.y=actor.position.y;state.z=actor.position.z;}
        if(!state.headingChangedByScript)state.heading=actor.yaw-90;
        if(!state.velocityChangedByScript) {const float a=actor.yaw*radians,c=std::cos(a),s=std::sin(a);state.velocity={c*vehicle.speed-s*vehicle.lateralSpeed,s*vehicle.speed+c*vehicle.lateralSpeed,vehicle.verticalSpeed};state.speed=vehicle.speed;}
        if(!state.healthChangedByScript) {state.health=vehicle.health;state.alive=vehicle.health>0;}
        if(slot==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0)state.driver=0;
        else if(state.driver==0)state.driver=-1;
    }
    environment.x=playerPosition.x;environment.y=playerPosition.y;environment.z=playerPosition.z;environment.heading=playerHeading-90;
    environment.currentWorldLevel=archive.nativeWorld().zones.worldLevelAt(playerPosition,environment.currentWorldLevel);
    environment.health=runtime.health;environment.armour=runtime.armour;
    environment.hour=runtime.clockHour;
    environment.wanted=runtime.wanted;environment.playerArrested=runtime.busted;
    CaptureMissionWeapons(runtime, environment);
    if(!environment.playerWarped) {
        environment.inVehicle=runtime.occupiedVehicle>=0;
        environment.playerPassengerSeat=runtime.playerVehicleSeat;
        environment.playerVehicleTransition=runtime.vehicleAction!=eVehicleAction::None;
        environment.occupiedMissionVehicle=-1;environment.occupiedVehicleModel=-1;
        if(runtime.occupiedVehicle>=0&&size_t(runtime.occupiedVehicle)<vehicles.size()) {
            const auto& occupied=runtime.vehicles[size_t(runtime.occupiedVehicle)];
            environment.occupiedMissionVehicle=occupied.scriptHandle;
            environment.occupiedVehicleModel=int32_t(occupied.nativeDefinition.modelId);
        }
    }
    {
        const auto point=camera.initialized?camera.eye:playerPosition;
        UpdateAnimatedEmpireEntities(environment,point.x,point.y);
    }
    environment.statistics=runtime.statistics;
    environment.modelsKilledByPlayer=runtime.modelsKilledByPlayer;
    std::vector<CPedTravelStart> beforeTraffic;
    std::map<int32_t, CMissionTravelStart> beforeMissionPositions;
    for (const auto& entry : environment.missionCharacters)
        beforeMissionPositions.emplace(entry.first,
            MissionTravelStart(entry.second,missionBlends[entry.first]));
    timer.switchTo(&CSimulationStages::scripts);
    if (!scripts.process(elapsed, false)) {
        CancelIdleCamera(camera, playerPosition);
        return;
    }
    HoldIntroMissionForRestart(environment,program,mission,script);
    runtime.statistics=environment.statistics;
    runtime.modelsKilledByPlayer=environment.modelsKilledByPlayer;
    seconds=environment.nativeScriptTimeStep*.02f;
    if(mission.state==eMissionState::Fault||mission.state==eMissionState::Unsupported) {fail(mission.diagnostic.empty()?program.status():mission.diagnostic);return;}
    timer.switchTo(&CSimulationStages::streaming);
    const auto updateMissionLocomotion = [&] {
        for (const auto& entry : environment.missionCharacters) {
            const auto& character = entry.second;
            // # Carjacking can add a driver after the model requests.
            if(character.creationSource==1&&character.pedStats.valid&&
                (character.vehicle>=0||environment.vcsPedFalls.count(entry.first))&&
                !missionAssets.count(character.model)&&!environment.specialModelNames.count(character.model)) {
                const auto asset=std::find_if(pedestrianAssets.begin(),pedestrianAssets.end(),
                    [&](const auto& item) {
                        return item.pedStats.valid&&int32_t(item.pedStats.modelId)==character.model;
                    });
                if(asset!=pedestrianAssets.end())missionAssets.emplace(character.model,*asset);
            }
            const auto previous=beforeMissionPositions.find(entry.first);
            MeasureMissionTravel(character,
                previous==beforeMissionPositions.end()?nullptr:&previous->second,seconds,missionBlends[entry.first]);
        }
    };
    updateMissionLocomotion();
    std::string error;
    for(const auto& clear:environment.clearAreaEvents) {
        ClearMissionRadius(runtime,vehicles,pedestrians,environment,
            {clear.x,clear.y,clear.z},clear.radius);
        if(clear.particles) {
            const auto inside=[&](const CParticle& particle) {
                const float dx=particle.position.x-clear.x,dy=particle.position.y-clear.y,dz=particle.position.z-clear.z;
                return dx*dx+dy*dy+dz*dz<=clear.radius*clear.radius;
            };
            runtime.particles.erase(std::remove_if(runtime.particles.begin(),runtime.particles.end(),inside),runtime.particles.end());
        }
    }
    environment.clearAreaEvents.clear();
    if(!applyBuildingSwaps(error)) {fail(error);return;}
    if(!prepareRequestedModels(error)) {fail(error);return;}
    UpdateCarGenerators(runtime,environment,archive.nativeWorld(),vehicles,playerPosition,vcs(),
        VcsCameraFieldOfView(environment.camera.active?environment.camera.fieldOfView:camera.fieldOfView,
            environment.camera.vcsFieldOfViewOverride),
        [this](uint32_t model) {
            if(std::any_of(runtime.modelDefinitions.begin(),runtime.modelDefinitions.end(),
                [model](const auto& item){return item.modelId==model;}))return true;
            CGameModel asset;
            std::string diagnostic;
            if(!LoadGameVehicle(archive,model,asset,diagnostic))return false;
            registerVehicleAsset(std::move(asset));
            return true;
        },
        [this](size_t removed) {
            if(removed<vehicleDriverBlends.size())
                vehicleDriverBlends.erase(vehicleDriverBlends.begin()+removed);
        });
    {
        const auto point=camera.initialized?camera.eye:playerPosition;
        UpdateAnimatedEmpireEntities(environment,point.x,point.y);
    }
    if (!ApplyMissionWeapons(runtime, environment, error, vcs())) {
        fail(error);
        return;
    }
    for(auto& entry:environment.missionVehicles) {
        const int handle=entry.first;auto& state=entry.second;
        if(state.deleted) {RemoveMissionVehicle(runtime,vehicles,environment,handle);continue;}
        int slot=state.spawnedSlot;
        if(slot<0||size_t(slot)>=vehicles.size()||size_t(slot)>=runtime.vehicles.size()||
            runtime.vehicles[size_t(slot)].scriptHandle!=handle) {
            if(!constructMissionVehicle(handle,error)) {fail(error);return;}
            slot=state.spawnedSlot;
        }
        auto& vehicle=runtime.vehicles[size_t(slot)];auto& actor=vehicles[size_t(slot)];
        ApplyMissionVehicleOverrides(vehicle,actor,environment,handle);
        ApplyMissionVehicleTransform(vehicle,actor,state,environment);
        vehicle.positionFrozen=state.positionFrozen;vehicle.collisionEnabled=state.collisionEnabled;vehicle.loadCollision=state.loadCollision;vehicle.visible=state.visible;vehicle.renderAlpha=state.renderAlpha;
        vehicle.canBeDamaged=state.canBeDamaged;vehicle.onlyDamagedByPlayer=state.onlyDamagedByPlayer;vehicle.damageProofs=state.damageProofs;
        vehicle.siren=state.siren;vehicle.doorLock=state.doorLock;vehicle.wrecked=state.wrecked;
        if(state.extinguishRequested) {vehicle.burning=false;vehicle.engineFireSpent=true;state.extinguishRequested=false;}
        if(state.healthChangedByScript)vehicle.health=state.health;
        if(state.primaryColor>=0)vehicle.primaryColor=state.primaryColor;if(state.secondaryColor>=0)vehicle.secondaryColor=state.secondaryColor;
        if(state.scriptStatus>=0)vehicle.parked=state.scriptStatus==4||state.scriptStatus==5;
        if(state.driver>=0)vehicle.hasDriver=state.aiActive;
        state.headingChangedByScript=state.velocityChangedByScript=state.movedByScript=state.healthChangedByScript=false;
    }
    if(environment.playerWarped) {
        int slot=-1;
        if(environment.inVehicle) {const auto found=environment.missionVehicles.find(environment.occupiedMissionVehicle);if(found!=environment.missionVehicles.end())slot=found->second.spawnedSlot;}
        if(!environment.inVehicle||slot>=0) {
            runtime.occupiedVehicle=slot;runtime.playerVehicleSeat=slot>=0?environment.playerPassengerSeat:-1;
            runtime.vehicleAction=eVehicleAction::None;runtime.transitionVehicle=-1;environment.playerWarped=false;
            runtime.jumpLaunching=runtime.jumpFromLaunch=runtime.jumpHorizontalValid=false;
            runtime.jumpHorizontalVelocity={};runtime.verticalSpeed=0;
            runtime.airborneTime=runtime.landingTime=0;
            runtime.playerFall={};
            runtime.playerReaction.reset();runtime.vehicleExitPose={};
            runtime.playerVehicleContact={};runtime.playerBulletReaction={};
            runtime.statisticsPositionValid=false;runtime.pedestrianContactPlayerVelocity={};
        }
    }
    playerPosition={environment.x,environment.y,environment.z};playerHeading=environment.heading+90;
    runtime.playerControl=environment.control&&!environment.resprayControlsHeld()&&(!environment.playerPositionFrozen||
        (VcsRemoteVehicleSlot(runtime)>=0));
    runtime.maxWanted=std::clamp(environment.maxWanted,0,6);
    runtime.policeIgnorePlayer=environment.policeIgnorePlayer;
    runtime.wantedMultiplier=environment.wantedMultiplier;
    runtime.visibleArea=environment.area;
    const auto wind=WeatherWindVector(unsigned(std::max<int16_t>(0,environment.weatherState.previous)),
        unsigned(std::max<int16_t>(0,environment.weatherState.current)),environment.weatherState.interpolation,
        windDirectionDegrees);
    runtime.windVelocity={wind[0],wind[1],wind[2]};
    if(archive.isPsp())
        archive.nativeWorld().pspWaterSurface.update(environment.gameMilliseconds,
            std::hypot(wind[0],wind[1]),environment.vcsSwimmingBoundary.waveStrength);
    if(environment.wantedResetRequested) {
        SetGameWantedLevel(runtime,std::clamp(environment.wanted,0,runtime.maxWanted));
        environment.wantedResetRequested=false;
    }
    ApplyMissionClock(runtime,environment);
    runtime.health=environment.health;runtime.armour=environment.armour;
    timer.switchTo(&CSimulationStages::population);
    runtime.walkSpeed=playerAnimation.locomotionSpeed(ePedMotion::Walk);
    runtime.runSpeed=playerAnimation.locomotionSpeed(ePedMotion::Run);
    runtime.sprintSpeed=playerAnimation.locomotionSpeed(ePedMotion::Sprint);
    runtime.playerRunStopDuration={playerAnimation.runStopDuration(0),playerAnimation.runStopDuration(1)};
    runtime.playerLocomotionPhase=playerBlend.locomotionPhase;
    runtime.jumpLaunchDuration=playerAnimation.movementActionDuration(ePedMotion::Jump);
    runtime.jumpLandingDuration=playerAnimation.movementActionDuration(ePedMotion::Land);
    if(runtime.jumpLandingDuration<=0)runtime.jumpLandingDuration=.35f;

    // # Apply road closures to traffic and mission vehicles.
    runtime.appliedRoadChanges=ApplyNativeRoadChanges(runtime.livePaths,
        environment.roadChanges,runtime.appliedRoadChanges);
    UpdateEscalators(runtime.escalators,archive.nativeWorld(),camera.eye,environment.gameMilliseconds,
        EscalatorFreeObjectSlots(runtime.escalators,environment.objects.size()),bool(escalatorStepAsset),
        [this](const CVector& point,float radius) {
            return !environment.sphereOnScreen||environment.sphereOnScreen({point.x,point.y,point.z},radius);
        });
    if(!environment.cutscene.playing) {
        // # Load one missing pedestrian model per frame.
        if(environment.streamingEnabled&&environment.pedDensityMultiplier>0) {
            const auto population=NativePopulationAt(environment,playerPosition,runtime.clockHour);
            for(uint32_t id:PopulationPedestrianModels(environment,population,runtime.pedestrianGroups,
                false)) {
                    if(std::any_of(pedestrianAssets.begin(),pedestrianAssets.end(),
                        [id](const auto& asset){return asset.pedStats.valid&&asset.pedStats.modelId==id;})||
                        !runtime.populationModelsAttempted.insert(id).second)continue;
                    size_t entry=0;std::string name,diagnostic;
                    std::vector<CGameModel> decoded;
                    if(archive.findModelDirEntryByModelId(id,entry,name)&&
                        loadGameplayModels(name,decoded,diagnostic))
                        for(auto& asset:decoded)if(asset.pedStats.valid&&asset.pedStats.modelId==id) {
                            if(!PreparePedModelAnimations(archive,{int32_t(id)},{},
                                playerAnimation,pedestrianAnimation,diagnostic)) {fail(diagnostic);return;}
                            if(!pedestrianAnimation.selectLocomotionGroup(
                                asset.pedStats.animationGroup,diagnostic)) {
                                pedestrianAnimation.loadAnimationGroup(archive,
                                    asset.pedStats.animationGroup,diagnostic);
                                if(!pedestrianAnimation.selectLocomotionGroup(
                                    asset.pedStats.animationGroup,diagnostic))
                                    pedestrianAnimationStatus="Pedestrian "+asset.name+" animation group "+
                                        std::to_string(asset.pedStats.animationGroup)+": "+diagnostic;
                            }
                            runtime.pedestrianModelStats.push_back(asset.pedStats);
                            runtime.pedestrianModelRoles.push_back(ServicePedestrianRole(asset.name,vcs(),asset.pedStats));
                            pedestrianAssets.push_back(std::move(asset));
                            environment.residentModels.insert(int32_t(id));
                        }
                    break;
                }
        }
        const auto previous=pedestrians;
        std::vector<size_t> previousModels;
        for(size_t i=0;i<previous.size()&&i<runtime.pedestrians.size();++i)
            previousModels.push_back(runtime.pedestrians[i].model);
        RefreshPedestrians(runtime,runtime.livePaths,archive.nativeWorld(),
            pedestrians,playerPosition,camera.yaw,vehicles);
        pedestrianBlends.resize(pedestrians.size());
        for(size_t i=0;i<pedestrians.size()&&i<runtime.pedestrians.size();++i) {
            const auto& position=pedestrians[i].position;
            if(i>=previous.size()||i>=previousModels.size()||
                previousModels[i]!=runtime.pedestrians[i].model||
                position.x!=previous[i].position.x||position.y!=previous[i].position.y||position.z!=previous[i].position.z)
                pedestrianBlends[i]={};
        }
        timer.switchTo(&CSimulationStages::garages);
        std::string garageError;
        if(!AdvanceVcsSafehouseGarages(runtime,vehicles,seconds,garageError)) {
            fail(garageError);return;
        }
        timer.switchTo(&CSimulationStages::traffic);
        CarryEscalatorActors(runtime,archive.nativeWorld(),pedestrians,playerPosition);
        beforeTraffic=PedTravelStarts(pedestrians,runtime.pedestrians);
        UpdateGameTraffic(runtime,runtime.livePaths,pedestrians,vehicles,playerPosition,seconds,&archive.nativeWorld());
        if(!runtime.vehiclePhysicsError.empty()) {fail(runtime.vehiclePhysicsError);return;}
        DispatchPolice(runtime,archive.nativeWorld(),pedestrians,playerPosition,camera.yaw,seconds);
        pedestrianBlends.resize(pedestrians.size());
        for(size_t i=0;i<pedestrians.size()&&i<runtime.pedestrians.size();++i) {
            const auto& ped=runtime.pedestrians[i];
            auto& blend=pedestrianBlends[i];
            if(i>=beforeTraffic.size()||!beforeTraffic[i].matches(ped)) {
                blend={};
                continue;
            }
            std::string diagnostic;
            AdvanceAmbientTravel(pedestrianAnimation,runtime,pedestrians[i],
                i,vcs(),seconds,beforeTraffic[i],blend,diagnostic);
        }
    }
    if(environment.cutscene.playing) {
        runtime.playerReaction.reset();runtime.vehicleExitPose={};environment.playerWalkTask.clear();
    }
    const CVector beforeMovement = playerPosition;
    timer.switchTo(&CSimulationStages::player);
    if (input.pcControls && cameraInput.freeAim && PlayerUsesBareHands(runtime)) {
        aimHeld = true;
        cameraInput.freeAim = false;
    }
    const bool aimingInput=(aimHeld||cameraInput.freeAim)&&!input.cancelAim;
    UpdatePlayerCombatControls(runtime,input,aimingInput);
    if(input.cancelAim) {aimHeld=false;cameraInput.freeAim=false;}
    runtime.playerAiming = (aimingInput||runtime.playerReaction.holding()) && CanAimGameWeapon(runtime);
    if (!aimHeld&&!runtime.playerReaction.holding()) ClearGameTarget(runtime);
    if(!environment.cutscene.playing) {
        const bool rawJump=jump;
        PrepareGameTarget(runtime,archive.nativeWorld(),pedestrians,
            playerPosition,playerHeading,aimHeld);
        PrepareGameFreeAim(runtime,archive.nativeWorld(),pedestrians,
            playerPosition,playerHeading,camera,cameraInput,seconds);
        const bool cancelVehicleEntry=interact&&PlayerCanCancelHijack(runtime);
        const bool reactionMovement=(!cancelVehicleEntry&&!runtime.vehicleExitPose.active&&
            UpdatePlayerCombatReactions(runtime,
            runtime.playerReaction,runtime.reactionBindings,archive.nativeWorld(),pedestrians,vehicles,
            playerPosition,playerHeading,jump,interact,aimingInput,fireHeld,reloadPressed,input.forward,seconds));
        CPadState movementInput=reactionMovement?CPadState{}:input;
        movementInput.weaponFireHeld=!reactionMovement&&fireHeld;
        movementInput.weaponAimHeld=!reactionMovement&&aimingInput;
        UpdateGamePlayer(runtime,archive.nativeWorld(),playerPosition,playerHeading,camera.yaw,
            movementInput,reactionMovement?false:jump,reactionMovement?false:interact,vehicles,seconds);
        UpdateVcsJetSkiOccupants(runtime,vehicles,playerPosition,playerHeading,seconds);
        if(!runtime.vehiclePhysicsError.empty()) {fail(runtime.vehiclePhysicsError);return;}
        if(reactionMovement)runtime.jumpButtonHeld=rawJump;
        for(size_t i=0;i<vehicles.size()&&i<runtime.vehicles.size();++i)
            UpdateVehicleWheelTravel(runtime.vehicles[i],vehicles[i],seconds);
        UpdatePlayerVehicleStunts(runtime,vehicles);
        environment.x=playerPosition.x;environment.y=playerPosition.y;environment.z=playerPosition.z;environment.heading=playerHeading-90;
        const auto pickupModelName=[this](int32_t model) {
            if(model<0)return script.scriptObjectName(model);
            size_t index=0;std::string name;
            archive.findModelDirEntryByModelId(uint32_t(model),index,name);
            return name;
        };
        UpdateMissionPickups(environment,runtime,pickupModelName,vcs(),
            VcsWardrobe::shirtHandle(program.persistentSaveGlobals(),archive.isPsp()));
        updateCombatPoseAnchors();
        CManualAimInput manualInput;
        manualInput.look = cameraInput;
        {
            manualInput.zoomIn = VcsPadState(environment,32)!=0;
            manualInput.zoomOut = VcsPadState(environment,33)!=0;
        }
        manualInput.head=runtime.playerHead;
        manualInput.headValid=runtime.playerHeadValid;
        manualInput.torso = runtime.playerTorso;
        manualInput.torsoValid = runtime.playerTorsoValid;
        manualInput.shoulder = runtime.playerShoulder;
        manualInput.shoulderValid = runtime.playerShoulderValid;
        manualInput.controlEnabled = runtime.playerControl && environment.cameraControlEnabled;
        manualInput.suspended = environment.playerWalkTask.active||runtime.playerWater.active ||
            runtime.vehicleAction != eVehicleAction::None;
        if(runtime.equippedWeapon<runtime.weapons.size()&&runtime.equippedWeapon<runtime.inventory.size()&&
            runtime.heldWeaponInventory().owned) {
            manualInput.nativeWeapon=runtime.weapons[runtime.equippedWeapon].nativeId;
            manualInput.weaponRange=runtime.weapons[runtime.equippedWeapon].range;
        }
        if (aimingInput && runtime.playerControl &&
            runtime.equippedWeapon < runtime.weapons.size() &&
            runtime.equippedWeapon < runtime.inventory.size()) {
            const auto& inventory = runtime.heldWeaponInventory();
            const auto& weapon = runtime.weapons[runtime.equippedWeapon];
            if (inventory.owned && inventory.ammunition > 0) {
                manualInput.weaponMode=PlayerWeaponManualAimMode(runtime,weapon.nativeId);
            }
        }
        runtime.manualAimActive = UpdateManualAimCamera(camera,
            environment, playerPosition, playerHeading, manualInput, archive.nativeWorld());
        runtime.manualAimMode = runtime.manualAimActive ? camera.manualAimMode : 0;
        if (runtime.manualAimActive) {
            runtime.freeAimActive=camera.freeAimActive=false;
            runtime.manualAimOrigin = camera.eye;
            runtime.manualAimTarget = camera.target;
            runtime.aimPitch = camera.pitch;
            if(!environment.inVehicle&&runtime.manualAimMode!=11)
                playerHeading = camera.yaw;
        }
        RefreshGameFreeAim(runtime,archive.nativeWorld(),pedestrians,
            playerPosition,playerHeading,camera);
        TrackNewPedestrians(beforeTraffic,pedestrians,runtime.pedestrians);
        UpdateGameWeapons(runtime, archive.nativeWorld(), pedestrians,
            playerPosition, playerHeading, camera.yaw, aimHeld && !runtime.playerWater.active,
            fireHeld && !runtime.playerWater.active, reloadPressed && !runtime.playerWater.active,
            seconds,&vehicles,reactionMovement?0:driveBySide);
        updateMissionLocomotion();
        pedestrianBlends.resize(pedestrians.size());
        for(size_t index=0;index<pedestrians.size()&&index<runtime.pedestrians.size()&&
            index<beforeTraffic.size();++index) {
            const auto& ped=runtime.pedestrians[index];
            auto& start=beforeTraffic[index];
            if(!start.matches(ped))continue;
            auto& blend=pedestrianBlends[index];
            std::string diagnostic;
            if(!AdvanceAmbientTravel(pedestrianAnimation,runtime,pedestrians[index],
                index,vcs(),seconds,start,blend,diagnostic))continue;
            if(blend.measuredSpeed<=.001f||ped.water.active||ped.health<=0||
                (ped.stats.statIndex==39))continue;
            float advance=blend.locomotionPhase-start.phase;
            if(advance<0)advance+=1;
            const unsigned foot = VcsFootstepCrossing(blend.locomotionPhase * start.duration,
                advance * start.duration, start.duration);
            if(foot) {
                const auto& position=pedestrians[index].position;
                const CVector top{position.x,position.y,position.z+1.0f};
                const CVector bottom{position.x,position.y,position.z-2.0f};
                uint8_t surface=0;
                if(TraceNativeGround(archive.nativeWorld(),top,bottom,surface)<1.0f)
                    QueuePedFootstepSound(runtime,int(index),position,surface,foot,
                        AmbientPedMotion(ped,vcs(),blend)==ePedMotion::Run?4:2);
            }
        }
        environment.heading = playerHeading - 90;
    } else {
        ClearGameTarget(runtime);
        runtime.playerAiming = false;
        runtime.freeAimActive=camera.freeAimActive=false;
    }
    environment.hour=runtime.clockHour;
    environment.wanted=runtime.wanted;
    PruneMissionRadarBlips(environment,vcs());
    timer.switchTo(&CSimulationStages::restart);
    if(!updatePlayerRestart())return;
    std::string taxiError;
    if(!UpdateRestartTaxi(runtime,environment,vehicles,runtime.restartTaxi,
        playerPosition,playerHeading,taxiError)) {fail(taxiError);return;}
    timer.switchTo(&CSimulationStages::streaming);
    const bool wasPlaying=environment.cutscene.playing;
    const uint32_t cutsceneElapsed=wasPlaying&&cutsceneElapsedMilliseconds?cutsceneElapsedMilliseconds(elapsed):elapsed;
    if(!cutscene.update(cutsceneElapsed,mocap,archive,environment,error,true)) {
        fail("Cutscene: "+error);return;
    }
    runtime.missionText = environment.messageMilliseconds ? textUtf8(MissionFormattedText(
        environment, environment.messageKey, environment.messageNumbers, environment.messageStringKey)) : std::string{};
    uint64_t newestSubtitle = 0;
    for (const auto& slot : environment.audioSlots) {
        if (!environment.missionAudioSubtitleEnabled || !slot.playbackStarted || slot.finished ||
            slot.subtitleKey.empty() || slot.serial <= newestSubtitle) continue;
        std::u16string text;
        if (missionGxt.lookup(slot.subtitleKey, environment.missionText, text)) {
            newestSubtitle = slot.serial;
            runtime.missionText = textUtf8(text);
        }
    }
    if (environment.cutscene.playing) runtime.missionText.clear();
    UpdateLevelSplash(runtime, environment);
    runtime.missionHelp = textUtf8(MissionFormattedText(
        environment, environment.helpMessage, environment.helpMessageNumbers));
    const bool pagerDisplaySuppressed = environment.widescreen || environment.cutscene.playing ||
        !runtime.hud || !environment.wantsHud;
    runtime.pagerText = textUtf8(UpdateMissionPager(environment,pagerDisplaySuppressed));
    if(wasPlaying&&!environment.cutscene.playing&&environment.cutscene.finished) {
        environment.restorePlayerAfterCutscene();
        runtime.jumpLaunching=runtime.jumpFromLaunch=runtime.jumpHorizontalValid=false;
        runtime.jumpHorizontalVelocity={};runtime.verticalSpeed=0;
        runtime.airborneTime=runtime.landingTime=0;
        runtime.playerFall={};
        runtime.playerReaction.reset();runtime.vehicleExitPose={};
    }
    timer.switchTo(&CSimulationStages::player);
    UpdateScriptCameraFocus(environment);
    if(environment.camera.restoreRequested||runtime.entryCameraResetPending) {
        const bool aiming=(runtime.manualAimActive&&camera.manualAimActive)||
            (runtime.freeAimActive&&camera.freeAimActive);
        ResetStoriesCameraForTransition(camera,playerPosition,playerHeading,aiming);
        environment.camera.restoreRequested=false;
        runtime.entryCameraResetPending=false;
    }
    camera.aimPlayerRootValid = PedNativeRootWorldPoint(player.model, playerPosition,
        playerHeading, 1.8f, camera.aimPlayerRoot);
    camera.aimNativeWeapon = runtime.equippedWeapon < runtime.weapons.size() ?
        runtime.weapons[runtime.equippedWeapon].nativeId : -1;
    camera.aimFireType = runtime.equippedWeapon < runtime.weapons.size() ?
        runtime.weapons[runtime.equippedWeapon].fireType : -1;
    camera.aimTargetRootValid = GameTargetNativeRoot(runtime, camera.aimTargetRoot);
    camera.aimLocked = revcsHasTarget(runtime) && !environment.camera.active;
    camera.aimTarget = runtime.targetPosition;
    const bool vehicleCamera=runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<vehicles.size();
    const bool pspCameraControls = archive.isPsp();
    const bool pspPedLookBehind = pspCameraControls && !vehicleCamera &&
        environment.cameraControlEnabled && !environment.camera.active &&
        !environment.cutscene.playing && 
        LinuxPspNativeCamera(environment.padState, false, false, pspPreferences).lookBehind;
    if (pspPedLookBehind)
        ResetStoriesCamera(camera, playerPosition, playerHeading + 180.0f);
    else if (pspPedLookBehindActive)
        ResetStoriesCamera(camera, playerPosition, playerHeading);
    pspPedLookBehindActive = pspPedLookBehind;
    const bool idleCamera=UpdateIdleCamera(camera,runtime,environment,
        playerPosition,playerHeading,input,cameraInput,
        jump||interact||aimHeld||fireHeld||reloadPressed,!paused&&!pspPedLookBehind,
        seconds,archive.nativeWorld());
    runtime.vehicleEffectsLookingForward=true;
    runtime.nativeParticleLookDirection=pspPedLookBehind?3:0;
    if(vehicleCamera) {
        const auto& vehicle=runtime.vehicles[size_t(runtime.occupiedVehicle)];
        const auto& actor=vehicles[size_t(runtime.occupiedVehicle)];
        if(environment.cameraControlEnabled&&!environment.camera.active&&!environment.cutscene.playing&&
            !environment.widescreen&&!environment.cameraZoom.vehicle) {
            const size_t inward=environment.controllerMode==1?8:13;
            if(environment.padState[inward]&&!environment.previousPadState[inward])
                environment.cameraVehicleZoom=CycleVehicleCameraMode(environment.cameraVehicleZoom,-1,
                    int32_t(vehicle.nativeDefinition.modelId));
            if(environment.controllerMode==1&&environment.padState[9]&&!environment.previousPadState[9])
                environment.cameraVehicleZoom=CycleVehicleCameraMode(environment.cameraVehicleZoom,1,
                    int32_t(vehicle.nativeDefinition.modelId));
        }
        camera.vehicleMode=environment.cameraVehicleZoom;
        if(!environment.camera.active&&!runtime.manualAimActive&&!runtime.freeAimActive) {
            CVehicleCameraInput vehicleInput;
            vehicleInput.vehicleSlot=runtime.occupiedVehicle;
            if(environment.cameraControlEnabled) {
                vehicleInput.look=cameraInput;
                vehicleInput.lookLeft=VcsPadState(environment,8)!=0;
                vehicleInput.lookRight=VcsPadState(environment,9)!=0;
                vehicleInput.lookBehind=VcsPadState(environment,10)!=0;
                if (pspCameraControls) {
                    const auto pspLook = LinuxPspNativeCamera(environment.padState, true,
                        vehicle.nativeDefinition.domain == eVehicleDomain::Air, pspPreferences);
                    vehicleInput.lookLeft = pspLook.vehicleLeft;
                    vehicleInput.lookRight = pspLook.vehicleRight;
                    vehicleInput.lookBehind = pspLook.vehicleBehind;
                }
                // # Q and E work with either PSP control layout.
                if (driveBySide && environment.control) {
                    vehicleInput.lookLeft = driveBySide < 0;
                    vehicleInput.lookRight = driveBySide > 0;
                    vehicleInput.lookBehind = false;
                }
                if(!cameraInput.left&&!cameraInput.right&&cameraInput.yawDelta==0)
                    vehicleInput.look.yawDelta=-float(environment.padState[2])/128*100*seconds;
                if(!cameraInput.up&&!cameraInput.down&&cameraInput.pitchDelta==0)
                    vehicleInput.look.pitchDelta=float(environment.padState[3])/128*70*seconds;
            }
            vehicleInput.scriptedZoom=environment.cameraZoom.vehicle;
            vehicleInput.viceCityChase=runtime.viceCityChaseCamera;
            vehicleInput.zoom=environment.cameraZoom.vehicleCurrent;
            runtime.vehicleEffectsLookingForward=!(vehicleInput.lookBehind||vehicleInput.lookLeft||vehicleInput.lookRight);
            runtime.nativeParticleLookDirection=vehicleInput.lookBehind?3:
                vehicleInput.lookLeft?1:vehicleInput.lookRight?2:0;
            UpdateVehicleCamera(camera,vehicle,actor,vehicleInput,seconds,archive.nativeWorld());
        }
    } else {
        camera.requestedDistance=ScriptCameraDistance(environment,3.5f,false);
        if(!idleCamera&&!environment.camera.active&&!runtime.manualAimActive&&!runtime.freeAimActive)
            UpdateStoriesCamera(camera,playerPosition,playerHeading,
                environment.cameraControlEnabled?cameraInput:CCameraInput{},
                seconds,archive.nativeWorld(),true,!archive.isPsp()&&
                !environment.activeVcsCharacterAttachment(0));
    }
    if(environment.camera.active||runtime.manualAimActive||runtime.freeAimActive) {
        camera.vehicleCameraActive=false;
        camera.nativeFollowPedActive=false;
    }
    if(environment.camera.active&&environment.camera.positionSet&&environment.camera.targetSet) {
        auto& scriptCamera=environment.camera;
        const CVector previousEye=camera.initialized?camera.eye:
            CVector{scriptCamera.x,scriptCamera.y,scriptCamera.z};
        const CVector previousTarget=camera.initialized?camera.target:
            CVector{scriptCamera.targetX,scriptCamera.targetY,scriptCamera.targetZ};
        ApplyScriptCamera(scriptCamera,environment.gameMilliseconds,previousEye,previousTarget,
            camera.eye,camera.target);
        camera.initialized=true;
        camera.aimLocked=false;
        const float dx=camera.target.x-camera.eye.x,dy=camera.target.y-camera.eye.y;
        const float horizontal=std::hypot(dx,dy);
        if(horizontal>.0001f)camera.yaw=std::atan2(dy,dx)/radians;
        camera.pitch=std::atan2(camera.target.z-camera.eye.z,horizontal)/radians;
    }
    runtime.vehicleEffectsFirstPerson=camera.vehicleCameraActive&&camera.vehicleMode==0;
    VcsIntoxication::advance(environment);
    ApplyScriptViewEffects(camera,environment);
    const auto& shake=environment.cameraShake;
    const float shakeElapsed=float(uint32_t(environment.gameMilliseconds-shake.startedAt));
    if(shake.strength>shakeElapsed*.00028f)
        SampleCameraShake(environment);
    const int cameraVehicle=runtime.occupiedVehicle;
    if(cameraVehicle>=0&&size_t(cameraVehicle)<runtime.vehicles.size()&&
        size_t(cameraVehicle)<vehicles.size()) {
        const auto& vehicle=runtime.vehicles[size_t(cameraVehicle)];
        UpdateStoriesSpeedCamera(camera,environment,vehicle,vehicles[size_t(cameraVehicle)],seconds,
            !environment.camera.active&&!environment.cutscene.playing&&!environment.widescreen&&
            camera.vehicleCameraActive&&camera.vehicleMode>=0&&camera.vehicleMode<=3,archive.isPsp());
    } else ResetVehicleSpeedCamera(camera);
    if(runtime.playerRagdoll.active)playerPosition=runtime.playerPosition;
    if(UpdatePlayerDeathCamera(camera,runtime.playerRestart,lastVisibleCamera,runtime,
        environment,playerPosition,playerHeading,archive.nativeWorld()))
        runtime.vehicleEffectsFirstPerson=false;
    animationTime+=seconds;
    const float phaseAdvance=AdvancePlayerTravel(playerAnimation,runtime,playerPosition,
        playerHeading,playerPosition.x-beforeMovement.x,playerPosition.y-beforeMovement.y,seconds,
        PlayerLocomotionSoundAllowed(runtime),playerBlend,turnBank.rage);
    runtime.jumpRunBlend=playerBlend.gaitWeights[2];
    runtime.jumpSprintBlend=playerBlend.gaitWeights[3];
    if (runtime.health <= 0) playerMotion = ePedMotion::Dead;
    else if (runtime.playerWater.active) {
        playerMotion=VcsPedWaterMotion(vcs(),runtime.playerWater,runtime.movementSpeed);
    } else if ((runtime.jumpLaunching || !runtime.grounded) && runtime.occupiedVehicle < 0) {
        playerMotion = runtime.jumpLaunching || runtime.jumpFromLaunch ?
            ePedMotion::Jump : ePedMotion::Fall;
    } else if (runtime.landingTime > 0) playerMotion = ePedMotion::Land;
    else if (playerBlend.measuredSpeed > .001f && runtime.occupiedVehicle < 0) {
        playerMotion = VehicleApproachLocomotion(runtime.vehicleAction,
            runtime.vehicleTransitionPrepared,runtime.vehiclePhase.phase)?
                (runtime.playerSprintActive?ePedMotion::Sprint:
                    runtime.vehicleApproachMoveRatio>1.0f?ePedMotion::Run:ePedMotion::Walk):
            runtime.playerSprintActive ? ePedMotion::Sprint :
            environment.playerWalkTask.active?
                (environment.playerWalkTask.moveMode!=eScriptPlayerMoveMode::Walk?
                    ePedMotion::Run:ePedMotion::Walk):
                input.running ? ePedMotion::Run : ePedMotion::Walk;
    } else playerMotion = ePedMotion::Idle;
    if(phaseAdvance>0) {
        if(playerMotion>=ePedMotion::Walk&&playerMotion<=ePedMotion::Sprint) {
            const float duration=playerAnimation.locomotionDuration(playerMotion);
            QueuePlayerLocomotionSound(runtime,playerPosition,
                playerBlend.locomotionPhase,phaseAdvance,duration);
            ObserveVcsFootstepMarks(environment.playerVcsFootstepMarks,runtime.playerStats.statIndex,
                playerBlend.locomotionPhase*duration,phaseAdvance*duration,duration);
        }
    }
    const bool reloading = runtime.equippedWeapon < runtime.inventory.size() &&
        runtime.heldWeaponInventory().reloading > 0;
    const bool firing = runtime.playerShotSerial != playerBlend.weaponShotSerial ||
        (playerBlend.weaponIndex == runtime.equippedWeapon && playerBlend.upperActive &&
            !playerBlend.weaponReloading);
    const bool targetAiming = revcsHasTarget(runtime) || runtime.manualAimActive || runtime.freeAimActive;
    playerBlend.allowAimedLocomotion=false;
    prepareWeaponPose(playerAnimation, playerBlend, runtime, runtime.equippedWeapon,
        targetAiming || firing, reloading,
        runtime.playerMelee.active?runtime.playerMelee.moving:playerBlend.measuredSpeed>.1f,
        runtime.playerShotSerial, animationTime,
        -1, false, runtime.playerMelee.sequence);
    if(runtime.equippedWeapon<runtime.weapons.size()&&runtime.weapons[runtime.equippedWeapon].fireType==0) {
        playerBlend.weaponAnimationTime=runtime.playerMelee.active?runtime.playerMelee.elapsed:-1.0f;
        playerBlend.upperActive=runtime.playerMelee.active&&
            playerAnimation.selectWeaponAction(runtime.weapons[runtime.equippedWeapon],"fire",
                runtime.playerMelee.moving,runtime.playerMelee.sequence,-1,true,false);
    }
    ClearPoseTarget(playerBlend);
    playerBlend.presentationTime=animationTime;
    if(targetAiming) {
        const auto& target=runtime.freeAimActive?runtime.freeAimTarget:
            runtime.manualAimActive?runtime.manualAimTarget:runtime.targetPosition;
        std::array<float,16> frame{};
        if(PlayerPoseWorldFrame(vcs(),environment,player.model,playerPosition,playerHeading,1.8f,frame))
            SetPoseTarget(playerBlend,player.model,frame,target);
    }
    // # Without a target, fire in the direction the player faces.
    if (!targetAiming && firing && runtime.equippedWeapon < runtime.weapons.size() &&
        (runtime.weapons[runtime.equippedWeapon].nativeFlags & 0x80u) != 0) {
        playerBlend.weaponAimDirectionValid = true;
    }
    const auto association=environment.scriptedCharacterAnimations.find(0);
    const auto waitAnimation=environment.pedAnimationRequests.find(0);
    float waitAnimationTime=0;
    bool waitAnimationActive=false;
    if((environment.playerWaitState==23||environment.playerWaitState==24)&&
        waitAnimation!=environment.pedAnimationRequests.end()&&waitAnimation->second.durationMilliseconds>=0) {
        const uint32_t started=environment.playerWaitDeadline-
            uint32_t(waitAnimation->second.durationMilliseconds);
        waitAnimationTime=float(environment.gameMilliseconds-started)*.001f;
        const float duration=playerAnimation.retailAnimationDuration(
            waitAnimation->second.animationId,waitAnimation->second.animationGroup);
        waitAnimationActive=environment.playerWaitVersionB||
            (std::isfinite(duration)&&duration>0&&waitAnimationTime<duration);
    }
    const auto airPose=VcsPlayerAirPose(runtime);
    bool sampled=true;
    if(runtime.occupiedVehicle<0&&runtime.playerWater.active&&
        SampleSurfaceSwimmingPose(playerAnimation,player.model,runtime.playerWater,
            runtime.health>0,animationTime,playerBlend,playerPoints,error))sampled=true;
    else if(runtime.health<=0&&runtime.occupiedVehicle<0) {
        const auto ground=FindDeathGround(archive,
            !runtime.playerWater.active&&!environment.activeVcsCharacterAttachment(0)&&
            runtime.vehicleAction==eVehicleAction::None&&!VcsRagdoll::suppliesGeometry(runtime.playerRagdoll),
            player.model,playerPosition,playerHeading,1.8f);
        sampled=playerAnimation.sampleDeathAnimation(player.model,runtime.playerDeath.animation,
            runtime.playerDeathTime,playerPoints,error,&playerBlend.boneFrames,true,
            &playerBlend.poseTransition,runtime.playerDeath.blendRate,runtime.playerDeath.speed,animationTime,&ground);
    }
    else if(runtime.health>0&&(runtime.playerJetSkiFallActive||runtime.vehicleExitPose.active))
        sampled=SamplePlayerVehicleExit(playerAnimation,player.model,runtime,vehicles,
            archive.nativeWorld(),playerPosition,playerHeading,animationTime,playerBlend,playerPoints,error);
    else if(!environment.inVehicle&&airPose.animation<0&&
        !PlayerBulletReactionOwnsMovement(runtime)&&
        (environment.playerCrouch.active||environment.playerCrouch.poseFade.present))
        sampled=SampleCrouchPose(environment,runtime,0,playerAnimation,player.model,
            playerBlend,playerPoints,error);
    else if(association!=environment.scriptedCharacterAnimations.end())
        sampled=playerAnimation.sampleScriptAnimation(player.model,association->second.animation,association->second.group,
            environment.characterAnimationTime(0,0),association->second.weight,playerBlend,playerPoints,error);
    else if(waitAnimationActive)
        sampled=playerAnimation.sampleScriptAnimation(player.model,waitAnimation->second.animationId,
            waitAnimation->second.animationGroup,waitAnimationTime,1,playerBlend,playerPoints,error,true,
            waitAnimation->second.vcsOpcodePartial);
    else if(PlayerBulletReactionOwnsMovement(runtime)) {
        const auto& hit=runtime.playerBulletReaction;
        playerBlend.upperActive=false;playerBlend.weaponAiming=false;playerBlend.weaponAimBlend=0;
        sampled=playerAnimation.sampleRetailAnimationId(player.model,hit.animation,hit.time(runtime.elapsed),
            playerPoints,error,0,&playerBlend.boneFrames,ePedMotion::Idle,-1,1,true,
            &playerBlend.poseTransition,hit.blendRate());
    }
    else if(runtime.playerReaction.active()) {
        const auto pose=PlayerReactionPose(runtime.playerReaction);
        sampled=playerAnimation.sampleScriptAnimation(player.model,pose.animation,pose.group,pose.seconds,
            1,playerBlend,playerPoints,error);
    } else if(airPose.animation>=0) {
        sampled=SampleVcsAirPose(playerAnimation,player.model,airPose,archive.nativeWorld(),
            playerPosition,playerHeading,runtime.grounded,animationTime,playerBlend,playerPoints,error);
    } else if(runtime.occupiedVehicle<0&&runtime.grounded&&runtime.playerSprint.pose(vcs())>=0&&
        runtime.vehicleAction==eVehicleAction::None) {
        sampled=playerAnimation.sampleRetailAnimationId(player.model,runtime.playerSprint.pose(vcs()),
            runtime.playerSprint.poseTime(),playerPoints,error,0,&playerBlend.boneFrames,
            ePedMotion::Idle,-1,runtime.playerSprint.poseWeight(),true,
            &playerBlend.poseTransition,4.0f);
    } else if(runtime.occupiedVehicle<0&&(runtime.vehicleAction==eVehicleAction::None||
        VehicleApproachLocomotion(runtime.vehicleAction,
            runtime.vehicleTransitionPrepared,runtime.vehiclePhase.phase))) {
        const auto motion=runtime.vehicleAction!=eVehicleAction::None?
            (runtime.playerSprintActive?ePedMotion::Sprint:
                    runtime.vehicleApproachMoveRatio>1.0f?ePedMotion::Run:ePedMotion::Walk):playerMotion;
        sampled=turnBank.sampleLocomotion(runtime,playerAnimation,player.model,motion,animationTime,playerBlend,playerPoints,error);
    }
    // # Keep the vehicle pose when entering or leaving a car.
    if(sampled&&PlayerBulletReactionActive(runtime))
        sampled=playerAnimation.layerHitReaction(player.model,runtime.playerBulletReaction,
            runtime.elapsed,playerBlend,playerPoints,error);
    if(sampled&&runtime.occupiedVehicle<0)
        sampled=ApplyStandingPedLook(environment,vcs(),0,player.model,playerPosition,
            playerHeading,playerBlend,playerPoints,error);
    if(!sampled) {
        if(runtime.health<=0&&runtime.occupiedVehicle<0&&!environment.activeVcsCharacterAttachment(0)&&
            VcsRagdoll::suppliesGeometry(runtime.playerRagdoll))playerPoints.clear();
        else {fail("Player animation: "+error);return;}
    }
    if (playingGame) {
        gameStart.discardSpawnFootsteps(vcs(), runtime.soundEvents);
        gameStart.afterSimulation(environment, camera.initialized);
    }
    statusMessage = playingGame ? program.status() : "Test is running.";
    if(!pedestrianAnimationStatus.empty())statusMessage+=" "+pedestrianAnimationStatus;
}

bool CLinuxSession::samplePedestrian(size_t index,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    pedestrianBlends.resize(pedestrians.size());
    if(index>=pedestrianBlends.size()) {
        points.clear();
        error="The pedestrian is no longer available to animate.";
        return false;
    }
    return samplePedestrian(index,points,error,skinGeometry,pedestrianBlends[index]);
}

bool CLinuxSession::samplePedestrian(size_t index,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    CAnimationBlendState& blend) {
    if(!samplePedestrianBasePose(index,points,error,skinGeometry,blend))return false;
    const auto& ped=runtime.pedestrians[index];
    if(ped.health<=0||ped.water.active||ped.serviceVehicleIdentity||ped.coughTime>0||
        PlayerReactionHoldsTarget(runtime.playerReaction,eReactionTargetKind::Ambient,
            int32_t(index),ped.stats.modelId))return true;
    return pedestrianAnimation.layerHitReaction(pedestrianAssets[ped.model].model,ped.bulletReaction,
        runtime.elapsed,blend,points,error,skinGeometry);
}

bool CLinuxSession::samplePedestrianBasePose(size_t index,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    CAnimationBlendState& blend) {
    points.clear();
    if(index>=pedestrians.size()||index>=runtime.pedestrians.size()) {
        error="The pedestrian is no longer available to animate.";
        return false;
    }
    const auto& actor=pedestrians[index];
    const auto& ped=runtime.pedestrians[index];
    if(ped.model>=pedestrianAssets.size()||ped.scriptHandle>=0) {
        error="This pedestrian cannot be animated here because its model is missing or it belongs to a mission.";
        return false;
    }
    const auto& asset=pedestrianAssets[ped.model];
    if(ped.serviceVehicleIdentity) {
        const size_t slot=ServiceCrewVehicleSlot(runtime,vehicles,ped.serviceVehicleIdentity);
        if(slot>=vehicles.size()||slot>=runtime.vehicles.size())return false;
        const auto& vehicle=runtime.vehicles[slot];
        auto options=pedestrianAnimation.vehicleAnimationOptions(vehicle.nativeDefinition);
        options.seatRelative=true;options.passenger=true;
        options.rightHandSide=(ped.servicePassengerSeat%2==0);
        options.elapsedSeconds=animationTime;options.transition=&blend.poseTransition;
        if(ped.policeCrewExit.active) {
            VehicleMatrix seat;
            options.skinGeometry=skinGeometry;
            return VcsServicePassengerFrame(runtime,vehicles,ped,seat)&&
                SamplePoliceCrewExit(pedestrianAnimation,asset.model,ped.policeCrewExit,
                    ped.servicePassengerSeat+1u,seat,options,points,error,&blend.boneFrames);
        }
        return pedestrianAnimation.sampleVehicleAction(asset.model,"sit",0,options,points,error,
            nullptr,&blend.boneFrames);
    }
    const int32_t group=ped.stats.valid?ped.stats.animationGroup:asset.pedStats.animationGroup;
    blend.selectAmbientMovement(group,false);
    blend.setPedFrame(actor.position,actor.yaw);
    const bool stepping=blend.distanceDrivenPhase&&blend.measuredSpeed>=0?
        blend.measuredSpeed>.001f:ped.combatSpeed>.001f;
    const bool lawGun=ped.isPolice(vcs())&&ped.weapon<runtime.weapons.size()&&
        runtime.weapons[ped.weapon].fireType!=0;
    const bool lawReload=lawGun&&PoliceReloadPose(ped);
    blend.allowAimedLocomotion=false;
    CVector assailantAim{};
    const bool hasAssailantAim=VcsPoliceAssailantAimTarget(runtime,pedestrians,index,assailantAim)||
        GangRivalPoseTarget(runtime,pedestrians,index,assailantAim);
    const bool combatTarget=ped.hostile||hasAssailantAim;
    blend.pspPoliceCombatPose=archive.isPsp()&&ped.isPolice(true)&&
        (ped.state==ePedState::Combat||blend.weaponAimBlend>0);
    const bool aimCombat=combatTarget&&(!lawGun||ped.lawCombatAim);
    if(!pedestrianAnimation.selectLocomotionGroup(group,error)) {
        if(!pedestrianAnimation.selectLocomotionGroup(0,error))return false;
    }
    const float seconds=animationTime+float(index)*.17f;
    const bool policeWeaponAnimation=ped.usesPoliceWeaponAnimation(vcs(),archive.isPsp());
    prepareWeaponPose(pedestrianAnimation,blend,runtime,ped.weapon,
        aimCombat&&ped.health>0,ped.reloading>0&&(!lawGun||ped.lawCombatAim||lawReload),
        ped.melee.active?ped.melee.moving:stepping,
        ped.shotSerial,seconds,group,policeWeaponAnimation,ped.melee.sequence);
    const bool nativeRanged=ped.ranged.active&&ped.ranged.weapon==ped.weapon&&
        ped.health>0&&!ped.water.active&&ped.weapon<runtime.weapons.size()&&
        (!lawGun||ped.lawCombatAim||lawReload);
    blend.weaponAnimationTime=nativeRanged?ped.ranged.time:ped.melee.active?ped.melee.elapsed:-1.0f;
    if(ped.weapon<runtime.weapons.size()&&runtime.weapons[ped.weapon].fireType==0)
        blend.upperActive=ped.melee.active&&pedestrianAnimation.selectWeaponAction(runtime.weapons[ped.weapon],
            "fire",ped.melee.moving,ped.melee.sequence,group,combatTarget,policeWeaponAnimation);
    blend.weaponAnimationWeight=nativeRanged?ped.ranged.blend:1.0f;
    if(nativeRanged) {
        blend.upperActive=true;
        blend.weaponReloading=ped.ranged.reloading;
        blend.weaponAiming=aimCombat&&ped.state==ePedState::Combat;
        if(!pedestrianAnimation.selectWeaponAction(runtime.weapons[ped.weapon],
            ped.ranged.reloading?"reload":"fire",stepping,
            ped.melee.sequence,group,combatTarget,policeWeaponAnimation)) {
            error="The pedestrian weapon animation is unavailable.";
            return false;
        }
    }
    if(lawGun&&!ped.lawCombatAim&&!lawReload) {
        blend.upperActive=false;blend.weaponAiming=false;blend.weaponReloading=false;
        if(!blend.pspPoliceCombatPose)blend.weaponAimBlend=0;
        blend.weaponAnimationTime=-1.0f;
    }
    blend.walkSpeed=pedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
    blend.runSpeed=pedestrianAnimation.locomotionSpeed(ePedMotion::Run);
    if(ped.state==ePedState::Combat&&
        !blend.distanceDrivenPhase)blend.measuredSpeed=std::max(0.0f,ped.combatSpeed);
    ClearPoseTarget(blend);
    blend.presentationTime=seconds;
    if(ped.health>0&&blend.weaponAiming&&(hasAssailantAim||(ped.hostile&&runtime.health>0)))
        SetStandingPoseTarget(blend,asset.model,
            hasAssailantAim?assailantAim:PlayerPoseFocus(runtime));
    const auto motion=AmbientPedMotion(ped,vcs(),blend);
    const auto pairedPose = HeldVictimPose(runtime, eReactionTargetKind::Ambient,
        int32_t(index), ped.stats.modelId, ped.health <= 0 ? ped.pairedDeathPose : CPlayerReactionPose{});
    if (pairedPose.animation >= 0) {
        blend.upperActive = false; blend.weaponAimBlend = 0; blend.weaponAiming = false;
        return pedestrianAnimation.sampleScriptAnimation(asset.model, pairedPose.animation, pairedPose.group,
            pairedPose.seconds, 1, blend, points, error, skinGeometry);
    }
    if(runtime.busted&&runtime.arrestOfficer==int(index)&&ped.lawArrestTime>=0&&ped.health>0&&!ped.water.active) {
        const float duration=pedestrianAnimation.retailAnimationDuration(151,0);
        if(duration>0&&pedestrianAnimation.sampleRetailAnimationId(asset.model,151,
            std::min(std::max(0.0f,runtime.elapsed-ped.lawArrestTime),std::max(0.0f,duration-.001f)),
            points,error,0,&blend.boneFrames,ePedMotion::Idle,-1,1,skinGeometry,&blend.poseTransition,4,-1,seconds))return true;
    }
    if(ped.water.active&&SampleSurfaceSwimmingPose(pedestrianAnimation,
        asset.model,ped.water,ped.health>0,animationTime,blend,points,error,skinGeometry))return true;
    if(ped.state==ePedState::Dead) {
        const auto ground=FindDeathGround(archive,!ped.water.active&&(!VcsRagdoll::suppliesGeometry(ped.ragdoll)||skinGeometry),
            asset.model,actor.position,actor.yaw,1.8f,1.0f);
        return pedestrianAnimation.sampleDeathAnimation(asset.model,ped.death.animation,ped.deathTime,
            points,error,&blend.boneFrames,skinGeometry,&blend.poseTransition,
            ped.death.blendRate,ped.death.speed,seconds,&ground);
    }
    if(PlayerReactionHoldsTarget(runtime.playerReaction,
        eReactionTargetKind::Ambient,int32_t(index),ped.stats.modelId)) {
        const auto pose=PlayerReactionPose(runtime.playerReaction,true);
        return pedestrianAnimation.sampleScriptAnimation(asset.model,pose.animation,pose.group,
            pose.seconds,1,blend,points,error,skinGeometry);
    }
    if(ped.health>0&&!ped.water.active&&ped.coughTime<=0&&ped.bulletReaction.knockdown&&ped.bulletReaction.active(runtime.elapsed)) {
        blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
        if(pedestrianAnimation.sampleRetailAnimationId(asset.model,ped.bulletReaction.animation,
            ped.bulletReaction.time(runtime.elapsed),points,error,0,&blend.boneFrames,
            ePedMotion::Idle,-1,1,skinGeometry,&blend.poseTransition,
            ped.bulletReaction.blendRate()))return true;
    }
    if(ped.emergencyTreating&&ped.health>0&&!ped.water.active&&
        pedestrianAnimation.sampleScriptAnimation(asset.model,223,26,
            ped.emergencyTreatmentTime,1,blend,points,error,skinGeometry))return true;
    if(ped.threatAnimation>=0&&ped.health>0&&!ped.water.active)
        return pedestrianAnimation.sampleRetailAnimationId(asset.model,ped.threatAnimation,
            ped.threatAnimationTime,points,error,0,&blend.boneFrames,motion,
            blend.locomotionPhase,ped.threatBlend,skinGeometry,&blend.poseTransition);
    if(ped.contact.active()&&!ped.water.active&&ped.coughTime<=0&&!ped.melee.active&&!ped.ranged.active&&
        pedestrianAnimation.sampleRetailAnimationId(asset.model,ped.contact.animation,
            ped.contact.animationTime,points,error,0,&blend.boneFrames,motion,
            blend.locomotionPhase,ped.contact.weight(),skinGeometry,&blend.poseTransition,8))return true;
    if(!stepping&&ped.extendedCrouchBlend>0&&ped.health>0&&!ped.water.active&&ped.coughTime<=0&&
        ped.weapon<runtime.weapons.size()) {
        const auto& weapon=runtime.weapons[ped.weapon];
        if(SamplePspOfficerCrouch(pedestrianAnimation,asset.model,ped,weapon,blend,points,error,skinGeometry))return true;
        const int animationId=ped.extendedCrouch?215:155;
        const int animationGroup=ped.extendedCrouch?weapon.animationGroup:0;
        const float duration=pedestrianAnimation.retailAnimationDuration(animationId,animationGroup);
        const float elapsed=duration>0?std::clamp(ped.extendedCrouch?
                    (ped.fireFlash>0?weapon.crouchFireTime:weapon.crouchLoopStart):0.0f,
                    0.0f,std::max(0.0f,duration-.001f)):0.0f;
        if(pedestrianAnimation.sampleCrouchPose(asset.model,animationId,animationGroup,elapsed,
            ped.extendedCrouchBlend,blend,points,error,skinGeometry))return true;
    }
    if(!stepping&&ped.state==ePedState::Idle&&ped.health>0&&!ped.water.active&&ped.coughTime<=0&&
        !ped.hostile&&!ped.fleeActive&&!ped.melee.active&&!ped.ranged.active&&
        SamplePedRoutinePose(pedestrianAnimation,asset.model,ped.routine,vcs(),
            animationTime,blend,points,error,skinGeometry))return true;
    return pedestrianAnimation.sampleTree(asset.model,motion,seconds,blend,points,error,skinGeometry);
}

bool CLinuxSession::sampleMissionCharacter(int32_t handle,
    std::vector<CModelPoint>& points, std::string& error, bool skinGeometry) {
    if(!environment.missionCharacters.count(handle)) {
        points.clear();
        return false;
    }
    return sampleMissionCharacter(handle,points,error,skinGeometry,missionBlends[handle]);
}

bool CLinuxSession::sampleMissionCharacter(int32_t handle,
    std::vector<CModelPoint>& points, std::string& error, bool skinGeometry,
    CAnimationBlendState& blend) {
    if(!sampleMissionCharacterBasePose(handle,points,error,skinGeometry,blend))return false;
    const auto& character=environment.missionCharacters.at(handle);
    const auto& model=missionAssets.at(character.model).model;
    if(MissionBulletReactionActive(runtime,handle)&&
        !pedestrianAnimation.layerHitReaction(model,runtime.missionCombat.at(handle).bulletReaction,
            runtime.elapsed,blend,points,error,skinGeometry))return false;
    if(!environment.scriptedPedLooks.count(handle)||(character.vehicle>=0&&!character.attached))return true;
    return ApplyStandingPedLook(environment,vcs(),handle,model,
        {character.x,character.y,character.z},character.heading+90,
        blend,points,error,skinGeometry);
}

bool CLinuxSession::sampleMissionCharacterBasePose(int32_t handle,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,
    CAnimationBlendState& blend) {
    points.clear();
    const auto characterEntry = environment.missionCharacters.find(handle);
    if (characterEntry == environment.missionCharacters.end()) return false;
    const auto& character = characterEntry->second;
    const auto assetEntry = missionAssets.find(character.model);
    if (assetEntry == missionAssets.end()) return false;
    const auto& asset = assetEntry->second;
    blend.allowAimedLocomotion=false;
    auto& combat = runtime.missionCombat[handle];
    const auto pairedPose = HeldVictimPose(runtime, eReactionTargetKind::Mission,
        handle, uint32_t(character.model), character.health <= 0 ? combat.pairedDeathPose : CPlayerReactionPose{});
    if (pairedPose.animation >= 0) {
        blend.upperActive = false; blend.weaponAimBlend = 0; blend.weaponAiming = false;
        return pedestrianAnimation.sampleScriptAnimation(asset.model, pairedPose.animation, pairedPose.group,
            pairedPose.seconds, 1, blend, points, error, skinGeometry);
    }
    const auto fall=environment.vcsPedFalls.find(handle);
    if(character.alive&&character.health>0&&fall!=environment.vcsPedFalls.end()&&
        VehicleFallSupported(fall->second,vcs()))
        return SampleVehicleFall(pedestrianAnimation,asset.model,runtime,vehicles,
            fall->second,archive.nativeWorld(),{character.x,character.y,character.z},
            character.heading+90,animationTime,blend,points,error,skinGeometry);
    if(combat.water.active&&SampleSurfaceSwimmingPose(pedestrianAnimation,
        asset.model,combat.water,character.alive&&character.health>0,
        animationTime,blend,points,error,skinGeometry))return true;
    if(!character.alive||character.health<=0) {
        const float elapsed=character.deathRecorded?
            float(environment.gameMilliseconds-character.deathStartedAt)*.001f:0.0f;
        const int32_t death=NativeDeathAnimation(vcs(),character.animationId)?character.animationId:-1;
        blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
        const auto ground=FindDeathGround(archive,
            character.vehicle<0&&!character.attached&&!combat.water.active&&(!VcsRagdoll::suppliesGeometry(combat.ragdoll)||skinGeometry),
            asset.model,{character.x,character.y,character.z},character.heading+90,1.8f);
        return pedestrianAnimation.sampleDeathAnimation(asset.model,death,elapsed,points,error,
            &blend.boneFrames,skinGeometry,&blend.poseTransition,archive.isPsp()&&death>=0?character.animationBlend:4.0f,
            1.0f,animationTime,&ground);
    }
    const int nativeWeapon = character.currentWeapon;
    const auto selectedWeapon = std::find_if(runtime.weapons.begin(), runtime.weapons.end(),
        [&](const auto& weapon) { return weapon.nativeId == nativeWeapon; });
    combat.weapon = selectedWeapon == runtime.weapons.end() ? SIZE_MAX :
        size_t(selectedWeapon - runtime.weapons.begin());
    combat.nativeWeapon = nativeWeapon;
    blend.presentationTime=animationTime;
    const bool aiming=MissionPoseTarget(blend,asset.model,runtime,environment,handle,
        character,combat,1.8f);
    const int32_t locomotionGroup = environment.vcsFollowerLocomotionGroup(character, character.animationGroup);
    if(!pedestrianAnimation.selectLocomotionGroup(locomotionGroup,error)&&
        !pedestrianAnimation.selectLocomotionGroup(0,error))return false;
    blend.measuredSpeed=MissionTravelSpeed(character,blend);
    blend.pspPoliceCombatPose=archive.isPsp()&&
        (character.type==6||character.pedStats.name=="STAT_COP")&&
        (aiming||combat.melee.active||blend.weaponAimBlend>0);
    prepareWeaponPose(pedestrianAnimation, blend, runtime, combat.weapon, aiming,
        combat.reloading > 0, combat.melee.active?combat.melee.moving:blend.measuredSpeed>0, combat.shotSerial,
        animationTime, locomotionGroup, character.type == 6, combat.melee.sequence);
    const bool nativeRanged=combat.ranged.active&&combat.ranged.weapon==combat.weapon;
    blend.weaponAnimationWeight=nativeRanged?combat.ranged.blend:1.0f;
    blend.weaponAnimationTime=nativeRanged?combat.ranged.time:-1.0f;
    if(combat.standingGunAnimation&&combat.weapon<runtime.weapons.size()) {
        blend.weaponReloading=nativeRanged?combat.ranged.reloading:combat.reloading>0;
        blend.upperActive=(nativeRanged||blend.weaponReloading)&&pedestrianAnimation.selectWeaponAction(
            runtime.weapons[combat.weapon],blend.weaponReloading?"reload":"fire",
            blend.measuredSpeed>0,combat.shotSerial,locomotionGroup,aiming,true);
    }
    if(combat.weapon<runtime.weapons.size()&&runtime.weapons[combat.weapon].fireType==0) {
        blend.weaponAnimationTime=combat.melee.active?combat.melee.elapsed:-1.0f;
        blend.upperActive=combat.melee.active&&pedestrianAnimation.selectWeaponAction(runtime.weapons[combat.weapon],
            "fire",combat.melee.moving,combat.melee.sequence,locomotionGroup,aiming,character.type==6);
    }
    blend.walkSpeed = pedestrianAnimation.locomotionSpeed(ePedMotion::Walk);
    blend.runSpeed = pedestrianAnimation.locomotionSpeed(ePedMotion::Run);
    if(PlayerReactionHoldsTarget(runtime.playerReaction,eReactionTargetKind::Mission,
        handle,uint32_t(character.model))) {
        const auto pose=PlayerReactionPose(runtime.playerReaction,true);
        return pedestrianAnimation.sampleScriptAnimation(asset.model,pose.animation,pose.group,
            pose.seconds,1,blend,points,error,skinGeometry);
    }
    const auto airPose=VcsMissionAirPose(combat);
    if(airPose.animation<0&&blend.measuredSpeed==0&&(character.vehicle<0||character.attached)&&
        (character.crouch.active||character.crouch.poseFade.present)&&
        !MissionBulletReactionOwnsMovement(runtime,handle))
        return SampleCrouchPose(environment,runtime,handle,pedestrianAnimation,
            asset.model,blend,points,error,skinGeometry);
    if (combat.water.active)
        return pedestrianAnimation.sampleTree(asset.model,
            VcsPedWaterMotion(vcs(),combat.water,character.movementSpeed),
            animationTime,blend,points,error,skinGeometry);
    if (combat.coughTime>0)
        return pedestrianAnimation.sampleTree(asset.model,ePedMotion::Cough,
            animationTime,blend,points,error,skinGeometry);
    if (MissionBulletReactionOwnsMovement(runtime,handle)) {
        blend.upperActive=false;blend.weaponAiming=false;blend.weaponAimBlend=0;
        if (pedestrianAnimation.sampleRetailAnimationId(asset.model,combat.bulletReaction.animation,
            combat.bulletReaction.time(runtime.elapsed),points,error,0,&blend.boneFrames,
            ePedMotion::Idle,-1,1,skinGeometry,&blend.poseTransition,
            combat.bulletReaction.blendRate())) return true;
    }
    const auto motion=MissionPedMotion(pedestrianAnimation,character,vcs(),blend,
        skinGeometry?&characterEntry->second.vcsFootstepMarks:nullptr);
    if (character.animationId >= 0) {
        return pedestrianAnimation.sampleScriptAnimation(asset.model, character.animationId,
            character.animationGroup, environment.characterAnimationTime(handle, character.animationStartedAt),
            character.animationBlend, blend, points, error, skinGeometry,
            motion, blend.locomotionPhase,
            character.vcsOpcodePartialGroup==character.animationGroup && character.vcsOpcodePartialAnimation==character.animationId);
    }
    if(airPose.animation>=0)
        return SampleVcsAirPose(pedestrianAnimation,asset.model,airPose,archive.nativeWorld(),
            {character.x,character.y,character.z},character.heading+90,combat.grounded,
            animationTime,blend,points,error,skinGeometry);
    if(combat.contact.active()&&character.vehicle<0&&!character.attached&&!character.positionFrozen&&
        !character.stayInSamePlace&&pedestrianAnimation.sampleRetailAnimationId(asset.model,
            combat.contact.animation,combat.contact.animationTime,points,error,0,&blend.boneFrames,
            motion,blend.locomotionPhase,combat.contact.weight(),skinGeometry,&blend.poseTransition,8))return true;
    return pedestrianAnimation.sampleTree(asset.model,motion,animationTime,blend,points,error,skinGeometry);
}

void CLinuxSession::updateCombatPoseAnchors() {
    runtime.playerHeadValid = runtime.playerTorsoValid = runtime.playerShoulderValid = false;
    runtime.playerMuzzleValid = false;
    const auto muzzle = [&](const CGameModel& asset,
        const CAnimationBlendState& blend, const std::array<float,16>& standingFrame,
        size_t weapon, CVector& point) {
        if (weapon >= runtime.weapons.size()) return false;
        const auto& definition = runtime.weapons[weapon];
        if (!definition.fireOffsetValid) return false;
        std::array<float,16> frame;
        if (!WeaponAttachmentFrame(asset.model.armatureBones(), blend.boneFrames,
            standingFrame, frame)) return false;
        return WeaponFirePoint(frame,definition.fireOffset,point);
    };
    std::vector<CModelPoint> points;
    std::string error;
    VehicleMatrix playerVehicleFrame{};
    auto playerQuery=playerBlend;
    const bool playerVehiclePose=runtime.health>0&&SamplePlayerVehicleQueryPose(
        playerAnimation,player.model,runtime,vehicles,animationTime,playerQuery,playerVehicleFrame,error);
    if(playerVehiclePose) {
        runtime.playerHeadValid=NativeRootPoseBoneWorldPoint(player.model,playerQuery.boneFrames,
            5,playerVehicleFrame,runtime.playerHead);
        runtime.playerTorsoValid=NativeRootPoseBoneWorldPoint(player.model,playerQuery.boneFrames,
            3,playerVehicleFrame,runtime.playerTorso);
        runtime.playerShoulderValid=NativeRootPoseBoneWorldPoint(player.model,playerQuery.boneFrames,
            22,playerVehicleFrame,runtime.playerShoulder);
        const auto oriented=VehicleMatrixProduct(playerVehicleFrame,
            ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(player.model)));
        runtime.playerMuzzleValid=muzzle(player,playerQuery,oriented,runtime.equippedWeapon,runtime.playerMuzzle);
    }
    std::array<float,16> driveByFrame{};
    const bool seatedDriveBy=runtime.health>0&&runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<vehicles.size()&&
        runtime.vehicleAction==eVehicleAction::None&&runtime.equippedWeapon<runtime.weapons.size()&&
        PlayerSeatedDriveByVehicle(environment,runtime.weapons[runtime.equippedWeapon].nativeId,&driveByFrame);
    if(!seatedDriveBy)playerBlend.seatedDriveBy={};
    const bool sideAim = !playerVehiclePose && !seatedDriveBy && runtime.driveBySide &&
        runtime.lastDriveByWeapon < runtime.weapons.size() && runtime.health > 0 &&
        runtime.vehicleAction == eVehicleAction::None && runtime.occupiedVehicle >= 0 &&
        size_t(runtime.occupiedVehicle) < runtime.vehicles.size() && size_t(runtime.occupiedVehicle) < vehicles.size();
    if(seatedDriveBy || sideAim) {
        const auto& vehicle=runtime.vehicles[size_t(runtime.occupiedVehicle)];
        const auto& actor=vehicles[size_t(runtime.occupiedVehicle)];
        auto& blend = seatedDriveBy ? playerBlend : playerQuery;
        const size_t weapon = seatedDriveBy ? runtime.equippedWeapon : runtime.lastDriveByWeapon;
        bool sampled = false;
        if (seatedDriveBy) {
            sampled = playerAnimation.sampleSeatedDriveBy(player.model,environment.occupiedMissionVehicle,
                runtime.playerVehicleSeat,SeatedDriveByLocalTarget(environment,driveByFrame,runtime.manualAimActive),
                animationTime,blend,points,error,false);
        } else {
            auto options = playerAnimation.vehicleAnimationOptions(vehicle.nativeDefinition);
            options.seatRelative = true;
            options.passenger = runtime.playerVehicleSeat >= 0;
            options.rightHandSide = options.passenger && runtime.playerVehicleSeat % 2 == 0;
            options.driveBySide = runtime.driveBySide;
            options.elapsedSeconds = animationTime;
            options.transition = &blend.poseTransition;
            options.skinGeometry = false;
            sampled = playerAnimation.sampleVehicleAction(player.model,"sit",0,options,points,error,nullptr,&blend.boneFrames);
        }
        if(sampled) {
            const auto seat=VehicleOccupantFrame(vehicle.nativeDefinition,
                {actor.position.x,actor.position.y,actor.position.z},actor.yaw,vehicle.nativeDefinition.previewMinimumZ,
                vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                unsigned(runtime.playerVehicleSeat+1),actor.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,
                VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
            const auto frame=VehicleMatrixProduct(seat,
                ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(player.model)));
            runtime.playerHeadValid=PoseBoneWorldPoint(player.model,blend.boneFrames,5,frame,runtime.playerHead);
            runtime.playerTorsoValid=PoseBoneWorldPoint(player.model,blend.boneFrames,3,frame,runtime.playerTorso);
            runtime.playerShoulderValid=PoseBoneWorldPoint(player.model,blend.boneFrames,22,frame,runtime.playerShoulder);
            runtime.playerMuzzleValid=(sideAim||blend.seatedDriveBy.ready)&&
                muzzle(player,blend,frame,weapon,runtime.playerMuzzle);
        }
    }
    if(runtime.health>0&&!runtime.playerHeadValid&&runtime.occupiedVehicle>=0&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&size_t(runtime.occupiedVehicle)<vehicles.size()&&
        runtime.vehicleAction==eVehicleAction::None&&environment.characterBoneMatrix) {
        VehicleMatrix frame;
        if(environment.characterBoneMatrix(0,5,frame)) {
            runtime.playerHead={frame[12],frame[13],frame[14]};runtime.playerHeadValid=true;
        }
    }
    if(runtime.health>0&&runtime.vehicleAction==eVehicleAction::Exit&&runtime.vehicleTransitionPrepared&&
        runtime.transitionVehicle>=0&&size_t(runtime.transitionVehicle)<runtime.vehicles.size()&&
        VcsHelicopterBailout(runtime.vehicles[size_t(runtime.transitionVehicle)].nativeDefinition,
            runtime.vehicleEntryVariant)&&environment.characterBoneMatrix) {
        const auto point=[&](int32_t bone,CVector& target) {
            VehicleMatrix frame;
            if(!environment.characterBoneMatrix(0,bone,frame))return false;
            target={frame[12],frame[13],frame[14]};return true;
        };
        runtime.playerHeadValid=point(5,runtime.playerHead);
        runtime.playerTorsoValid=point(3,runtime.playerTorso);
        runtime.playerShoulderValid=point(22,runtime.playerShoulder);
    }
    if (runtime.health > 0 && runtime.occupiedVehicle < 0 &&
        runtime.vehicleAction == eVehicleAction::None) {
        const bool continuation=runtime.playerJetSkiFallActive||runtime.vehicleExitPose.active;
        CAnimationBlendState query;
        if(continuation)query=playerBlend;
        auto& anchorBlend=continuation?query:playerBlend;
        if(continuation)
            SamplePlayerVehicleExit(playerAnimation,player.model,runtime,vehicles,archive.nativeWorld(),
                playerPosition,playerHeading,animationTime,anchorBlend,points,error,false);
        if (anchorBlend.boneFrames.empty())
            playerAnimation.sampleTree(player.model, playerMotion, animationTime,
                anchorBlend, points, error, false);
        std::array<float,16> standingFrame;
        const bool standingValid=PlayerPoseWorldFrame(vcs(),environment,player.model,playerPosition,
            playerHeading,1.8f,standingFrame);
        if(standingValid)CaptureSwimmingLimbs(runtime.playerWater,player.model,
            anchorBlend.boneFrames,standingFrame);
        runtime.playerHeadValid = standingValid&&PoseBoneWorldPoint(player.model, anchorBlend.boneFrames,
            5, standingFrame, runtime.playerHead);
        runtime.playerTorsoValid = standingValid&&PoseBoneWorldPoint(player.model, anchorBlend.boneFrames,
            3, standingFrame, runtime.playerTorso);
        runtime.playerShoulderValid = standingValid&&PoseBoneWorldPoint(player.model, anchorBlend.boneFrames,
            22, standingFrame, runtime.playerShoulder);
        runtime.playerMuzzleValid = standingValid&&muzzle(player,anchorBlend,standingFrame,
            runtime.equippedWeapon,runtime.playerMuzzle);
    }
    CaptureAmbientDriverAnchors(runtime,vehicles,pedestrianAssets,pedestrianAnimation,animationTime);
    pedestrianBlends.resize(pedestrians.size());
    for(size_t index=0;index<runtime.pedestrians.size();++index) {
        auto& ped=runtime.pedestrians[index];
        ped.headValid=ped.torsoValid=ped.nativeRootValid=ped.weaponMuzzleValid=false;
        if(index>=pedestrians.size()||ped.scriptHandle>=0||ped.health<=0||
            ped.model>=pedestrianAssets.size())continue;
        auto blend=pedestrianBlends[index];
        if(!samplePedestrian(index,points,error,false,blend))continue;
        const auto& asset=pedestrianAssets[ped.model];
        const auto& actor=pedestrians[index];
        if(ped.serviceVehicleIdentity) {
            VehicleMatrix seat;
            if(!VcsServicePassengerFrame(runtime,vehicles,ped,seat))continue;
            ped.headValid=NativeRootPoseBoneWorldPoint(asset.model,blend.boneFrames,5,seat,ped.head);
            ped.torsoValid=NativeRootPoseBoneWorldPoint(asset.model,blend.boneFrames,3,seat,ped.torso);
            ped.nativeRoot={seat[12],seat[13],seat[14]};ped.nativeRootValid=true;
            continue;
        }
        std::array<float,16> standingFrame;
        if(!StandingPedWorldFrame(asset.model,actor.position,actor.yaw,1.8f,standingFrame))continue;
        CaptureSwimmingLimbs(ped.water,asset.model,blend.boneFrames,standingFrame);
        ped.headValid=PoseBoneWorldPoint(asset.model,blend.boneFrames,5,standingFrame,ped.head);
        ped.torsoValid=PoseBoneWorldPoint(asset.model,blend.boneFrames,3,standingFrame,ped.torso);
        ped.nativeRoot={standingFrame[12],standingFrame[13],standingFrame[14]};
        ped.nativeRootValid=true;
        ped.weaponMuzzleValid=muzzle(asset,blend,standingFrame,ped.weapon,ped.weaponMuzzle);
    }
    for (const auto& entry : environment.missionCharacters) {
        const auto& character = entry.second;
        auto& combat = runtime.missionCombat[entry.first];
        combat.anchorsValid = combat.muzzleValid = combat.nativeRootValid = false;
        if (!character.alive || character.health <= 0)
            continue;
        const auto asset = missionAssets.find(character.model);
        if (asset == missionAssets.end()) continue;
        const auto task=environment.characterVehicleTasks.find(entry.first);
        const bool transitioning=task!=environment.characterVehicleTasks.end()&&task->second.animating;
        if(transitioning||(character.vehicle>=0&&!character.attached)) {
            auto query=missionBlends[entry.first];VehicleMatrix vehicleFrame{};
            if(SampleMissionVehicleQueryPose(pedestrianAnimation,asset->second.model,runtime,
                vehicles,entry.first,environment.gameMilliseconds,query,vehicleFrame,error)) {
                combat.anchorsValid=NativeRootPoseBoneWorldPoint(asset->second.model,
                    query.boneFrames,5,vehicleFrame,combat.head)&&
                    NativeRootPoseBoneWorldPoint(asset->second.model,
                        query.boneFrames,3,vehicleFrame,combat.torso);
                combat.nativeRoot={vehicleFrame[12],vehicleFrame[13],vehicleFrame[14]};
                combat.nativeRootValid=true;
                const auto oriented=VehicleMatrixProduct(vehicleFrame,
                    ScriptObjectMatrix(0,0,0,0,0,90-PedModelForwardAngle(asset->second.model)));
                combat.muzzleValid=muzzle(asset->second,query,oriented,combat.weapon,combat.muzzle);
                continue;
            }
            if(transitioning)continue;
        }
        if (character.vehicle >= 0 && !character.attached) {
            const auto transition = environment.characterVehicleTasks.find(entry.first);
            if (transition != environment.characterVehicleTasks.end() && transition->second.animating)
                continue;
            const auto vehicle = environment.missionVehicles.find(character.vehicle);
            if (vehicle == environment.missionVehicles.end()) continue;
            const int slot = vehicle->second.spawnedSlot;
            if (slot < 0 || size_t(slot) >= runtime.vehicles.size() || size_t(slot) >= vehicles.size())
                continue;
            const auto& state = runtime.vehicles[size_t(slot)];
            const auto& traffic = vehicles[size_t(slot)];
            if (state.nativeDefinition.nativeType != 6) continue;
            const int seat = character.passengerSeat;
            auto options = pedestrianAnimation.vehicleAnimationOptions(state.nativeDefinition,&state.vcsJetSkiPose.sample,&runtime.vehiclePhysicsError);
            options.seatRelative = true;
            options.passenger = seat >= 0;
            options.rightHandSide = seat >= 0 && seat % 2 == 0;
            SetDriverPose(options, state);
            auto blend = missionBlends[entry.first];
            options.elapsedSeconds=animationTime;
            options.transition=&blend.poseTransition;
            if (!pedestrianAnimation.sampleVehicleAction(asset->second.model, "sit", 0, options,
                points, error, nullptr, &blend.boneFrames)) continue;
            const auto frame = VehicleOccupantFrame(state.nativeDefinition,
                {traffic.position.x, traffic.position.y, traffic.position.z}, traffic.yaw,
                state.nativeDefinition.previewMinimumZ, state.suspension, state.bodyRoll - state.roadRoll,
                state.bodyPitch + state.roadPitch, unsigned(seat + 1), traffic.water,
                state.craneCarried ? &state.craneFrame : nullptr,VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
            if(!ApplyScriptedPedLook(environment,vcs(),entry.first,asset->second.model,
                PedLookSeatFrame(asset->second.model,frame),{frame[12],frame[13],frame[14]},
                blend,points,error,false,true))continue;
            combat.anchorsValid = NativeRootPoseBoneWorldPoint(asset->second.model,
                blend.boneFrames, 5, frame, combat.head) &&
                NativeRootPoseBoneWorldPoint(asset->second.model, blend.boneFrames, 3, frame, combat.torso);
            combat.nativeRoot = {frame[12], frame[13], frame[14]};
            combat.nativeRootValid = combat.anchorsValid;
            continue;
        }
        auto blend=missionBlends[entry.first];
        if(!sampleMissionCharacter(entry.first,points,error,false,blend))continue;
        if(character.attached) {
            std::array<float,16> root{};
            if(!VcsCharacterEntityFrame(environment,entry.first,root))continue;
            const auto orientation=ScriptObjectMatrix(0,0,0,0,0,
                90-PedModelForwardAngle(asset->second.model));
            const auto frame=VehicleMatrixProduct(root,orientation);
            combat.nativeRoot={root[12],root[13],root[14]};
            combat.nativeRootValid=true;
            combat.anchorsValid=PoseBoneWorldPoint(asset->second.model,blend.boneFrames,5,frame,combat.head)&&
                PoseBoneWorldPoint(asset->second.model,blend.boneFrames,3,frame,combat.torso);
            combat.muzzleValid=muzzle(asset->second,blend,frame,combat.weapon,combat.muzzle);
            continue;
        }
        const CVector position{character.x, character.y, character.z};
        std::array<float,16> standingFrame;
        const bool standingValid=StandingPedWorldFrame(asset->second.model,position,
            character.heading+90,1.8f,standingFrame);
        if(standingValid)CaptureSwimmingLimbs(combat.water,asset->second.model,
            blend.boneFrames,standingFrame);
        combat.nativeRootValid=standingValid;
        if(standingValid)combat.nativeRoot={standingFrame[12],standingFrame[13],standingFrame[14]};
        combat.anchorsValid = standingValid&&PoseBoneWorldPoint(asset->second.model,blend.boneFrames,
            5,standingFrame,combat.head)&&PoseBoneWorldPoint(asset->second.model,blend.boneFrames,
                3,standingFrame,combat.torso);
        combat.muzzleValid = standingValid&&muzzle(asset->second,blend,standingFrame,combat.weapon,combat.muzzle);
    }
    for (auto entry = missionBlends.begin(); entry != missionBlends.end();) {
        if (!environment.missionCharacters.count(entry->first)) entry = missionBlends.erase(entry);
        else ++entry;
    }
}

bool CLinuxSession::refreshNativeScenery(std::string& error) {
    auto scenery=std::make_unique<CArchiveBrowser>();
    CNativeSceneryReport report;
    if(!scenery->loadNativeScenery(archive,report,error)) {
        error="Vegetation and objects: "+error;
        return false;
    }
    if(!ApplyNativeObjectVisibility(*scenery,archive,environment.invisibleNativeObjects,error))
        return false;
    const auto existing=std::find_if(areas.begin(),areas.end(),
        [](const auto& area) {return area->hasNativeScenery();});
    if(existing==areas.end())areas.push_back(std::move(scenery));
    else **existing=std::move(*scenery);
    sceneryReport=std::move(report);
    nativeSceneryNeedsRefresh=false;
    ++sceneryRevision;
    WriteSceneryReport(std::clog,sceneryReport,archive.companionImgPath());
    SaveSceneryReport(sceneryReport,archive.companionImgPath(),
        gameDirectory/"reVCS-Scenery.log");
    error.clear();
    return true;
}

bool CLinuxSession::applyBuildingSwaps(std::string& error) {
    error.clear();
    if (environment.buildingModelSwapsChanged) {
        for (const auto& entry : environment.buildingModelSwaps) {
            const auto& instances=archive.nativeWorld().instances;
            const auto instance=std::find_if(instances.begin(),instances.end(),[&](const auto& item) {
                return ((uint64_t(item.poolHeader)<<32)|item.poolIndex)==entry.first;
            });
            if(instance!=instances.end()&&instance->modelId==entry.second.replacementModel)continue;
            if (!archive.replaceBuildingModel(entry.first,entry.second.replacementModel)) {
                error = "The building to replace is no longer on the map.";
                return false;
            }
            nativeSceneryNeedsRefresh=true;
        }
        environment.buildingModelSwapsChanged = false;
    }
    // # The most recent sector command takes priority.
    std::set<uint32_t> changedModelIds;
    for (const auto& command : environment.buildingSwapCommands) {
        for (const auto& area : areas) {
            if (command.group) area->setBuildingSwapGroup(command.key,command.state);
            else {
                area->setBuildingSwap(command.key,command.state);
                archive.applyBuildingSwaps(area->buildingSwaps(),
                    {{command.key,int32_t(command.state)}},&changedModelIds);
            }
        }
    }
    environment.buildingSwapCommands.clear();
    if(CArchiveBrowser::nativeSceneryUsesAnyModel(archive,changedModelIds))
        nativeSceneryNeedsRefresh=true;
    if(!changedModelIds.empty()&&!environment.invisibleNativeObjects.empty())
        environment.nativeObjectVisibilityChanged=true;
    const bool refresh=nativeSceneryNeedsRefresh;
    if(refresh&&!refreshNativeScenery(error))return false;
    if(refresh)environment.nativeObjectVisibilityChanged=true;
    if(refresh||environment.nativeObjectVisibilityChanged) {
        const CArchiveBrowser* scenery=nullptr;
        for(const auto& area:areas)if(area->hasNativeScenery()) {scenery=area.get();break;}
        for(const auto& area:areas)
            if(!ApplyNativeObjectVisibility(*area,archive,environment.invisibleNativeObjects,error,scenery))
                return false;
        environment.nativeObjectVisibilityChanged=false;
    }
    return true;
}
