// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/frontend/GameStart.h"
#include "src/core/GamePath.h"
#include "src/streaming/Archive.h"
#include "PortablePSPPreferences.h"
#include "src/animation/CutsceneMgr.h"
#include "src/control/TheScripts.h"
#include "src/core/Game.h"
#include "src/animation/PlayerTurnBank.h"
#include "src/control/scm/ScriptFile.h"
#include "src/text/Text.h"
#include <filesystem>
#include <functional>
#include <map>
#include <memory>

namespace revcs_save { struct State; }

class CLinuxSession {
public:
    CLinuxSession();
    ~CLinuxSession();
    bool loadGame(const std::filesystem::path& path, std::string& error);
    bool startGame(std::string& error, bool requireCutscenes = true);
    bool startTest(std::string& error);
    bool restartIntroMission(std::string& error);
    bool captureCheckpoint(revcs_save::State& state, std::string& error);
    bool restoreCheckpoint(revcs_save::State state, std::string& error);
    bool saveCheckpoint(const std::filesystem::path& path, std::string& error);
    bool loadCheckpoint(const std::filesystem::path& path, std::string& error);
    bool canSaveGame(std::string* error = nullptr) const;
    std::filesystem::path saveGameSlotPath(const std::filesystem::path& documents,
        int slot, bool previous = false) const;
    bool hasGameSaveSlot(const std::filesystem::path& documents, int slot) const;
    bool saveGameSlot(const std::filesystem::path& documents, int slot, std::string& error);
    bool loadGameSlot(const std::filesystem::path& documents, int slot, std::string& error);
    bool deleteGameSlot(const std::filesystem::path& documents, int slot, std::string& error);
    void stopGame();
    void tick(float seconds, const CPadState& input = {},
        const CCameraInput& cameraInput = {}, bool jump = false,
        bool interact = false, bool aimHeld = false, bool fireHeld = false,
        bool reloadPressed = false, const std::array<int16_t,20>* padInput = nullptr, uint8_t pspShoulders = 0);
    bool sampleMissionCharacter(int32_t handle, std::vector<CModelPoint>& points,
        std::string& error, bool skinGeometry = true);
    bool sampleMissionCharacter(int32_t handle, std::vector<CModelPoint>& points,
        std::string& error, bool skinGeometry, CAnimationBlendState& blend);
    bool sampleMissionCharacterBasePose(int32_t handle,std::vector<CModelPoint>& points,
        std::string& error,bool skinGeometry, CAnimationBlendState& blend);
    bool samplePedestrianBasePose(size_t index,std::vector<CModelPoint>& points,
        std::string& error,bool skinGeometry,CAnimationBlendState& blend);
    bool samplePedestrian(size_t index,std::vector<CModelPoint>& points,
        std::string& error,bool skinGeometry,CAnimationBlendState& blend);
    bool samplePedestrian(size_t index, std::vector<CModelPoint>& points,
        std::string& error, bool skinGeometry = true);
    std::string translateMissionText(const std::string& key, const std::string& table) const;
    std::string briefMessageText(const CScriptWorld::Message& message) const;
    std::array<uint8_t,4> presentationFade() const {
        const auto alpha=uint8_t(std::clamp(environment.fadeAlpha,0.0f,1.0f)*255);
        const auto& color=environment.fadingColor;
        if(active()&&archive.isPsp()&&!runtime.pauseMenu)return pspPreferences.screenFade(color,alpha);
        return {color[0],color[1],color[2],alpha};
    }
    float animationSeconds() const { return animationTime; }
    bool active() const { return running; }
    bool loaded() const { return worldLoaded; }
    bool hasGameData() const { return worldLoaded; }
    bool isPlayingGame() const { return playingGame; }
    bool scenePresentationReady() const { return !running || !playingGame || !gameStart.pending(); }
    bool suppressOpeningGate(const CScriptWorld::ScriptSound& sound) const {
        return gameStart.suppressOpeningGate(playingGame, sound);
    }
    bool vcs() const { return archive.gameVariant() == eDtzGameVariant::Vcs; }
    bool requestCutsceneSkip();
    const std::string& status() const { return statusMessage; }
    const std::filesystem::path& gameRoot() const { return gameDirectory; }

    CPortablePspPreferences pspPreferences;
    CDtzArchive archive;
    std::vector<std::unique_ptr<CArchiveBrowser>> areas;
    CNativeSceneryReport sceneryReport;
    uint64_t sceneryRevision = 0;
    std::map<uint8_t,CModelFile> nativeMarkerModels;
    CScriptFile script;
    CGxtFile missionGxt;
    CMocapArchive mocap;
    CCutsceneMgr cutscene;
    CScriptWorld environment;
    CRunningScript mission;
    CTheScripts program;
    CCamera camera;
    CGameModel player;
    CPedAnimations playerAnimation;
    CPlayerTurnBank turnBank;
    CPedAnimations pedestrianAnimation;
    std::string pedestrianAnimationStatus;
    CGame runtime;
    std::unique_ptr<CGameModel> escalatorStepAsset;
    std::string escalatorAssetStatus;
    CVector playerPosition;
    float playerHeading = 0;
    bool playerLoaded = false;
    ePedMotion playerMotion = ePedMotion::Idle;
    std::vector<CModelPoint> playerPoints;
    CAnimationBlendState playerBlend;
    std::map<int32_t, CGameModel> missionAssets;
    struct CompiledWorldAsset {
        size_t sourceArea=0;
        CDynamicGeometry geometry;
    };
    std::map<int32_t,CompiledWorldAsset> compiledWorldAssets;
    std::map<int32_t, CAnimationBlendState> missionBlends;
    std::vector<CGameModel> weaponAssets;
    std::vector<CGameModel> vehicleAssets;
    std::vector<CAnimationBlendState> vehicleDriverBlends;
    std::vector<CGameModel> pedestrianAssets;
    std::vector<CAnimationBlendState> pedestrianBlends;
    std::vector<CTrafficActor> vehicles;
    std::vector<CTrafficActor> pedestrians;
    std::function<bool(const std::array<float,3>&,std::string&)> preloadWorldScene;
    std::function<uint32_t(uint32_t)> cutsceneElapsedMilliseconds;
    std::function<bool(int32_t,std::vector<CScriptWorld::CreditsLine>&,std::string&)> prepareCredits;
    std::function<int32_t()> currentRadioChannel;
    std::function<int32_t(int32_t)> currentRadioChannelPosition;
    std::function<bool(int32_t)> musicStreamPlaying;
    std::function<uint64_t()> musicStreamPositionMilliseconds;
    std::function<bool(int32_t,bool,std::string&)> playMissionTune;
    std::function<void()> stopMissionTune;
    float windDirectionDegrees = 45.0f;
    bool paused = false;

private:
    bool worldLoaded = false;
    bool running = false;
    bool playingGame = false;
    CGameStart gameStart;
    bool pspPedLookBehindActive = false;
    float animationTime = 0;
    double millisecondRemainder = 0;
    std::filesystem::path gameDirectory;
    std::string statusMessage;
    bool loadGameplayModels(const std::string& name,std::vector<CGameModel>& assets,
        std::string& error) const;
    void setPlayerAsset(CGameModel&& asset);
    bool preparePlayer(std::string& error);
    bool prepareRequestedModels(std::string& error);
    void registerVehicleAsset(CGameModel asset);
    bool constructMissionVehicle(int32_t handle, std::string& error);
    bool nativeSceneryNeedsRefresh = false;
    bool refreshNativeScenery(std::string& error);
    bool applyBuildingSwaps(std::string& error);
    void updateCombatPoseAnchors();
    bool updatePlayerRestart();
    void bindEnvironment();
    void fail(const std::string& error);
};
