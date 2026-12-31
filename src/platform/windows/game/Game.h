// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

// # Both steps measure the same pedestrians. Keep their starting positions for this frame only.
struct CGameFrame {
    bool gameSceneAdvanced = false;
    std::vector<CPedTravelStart> trafficStarts;
    std::map<int32_t, CMissionTravelStart> beforeMissionCharacterPositions;

    void updateMissionCharacterMovement(float seconds) const {
        for (const auto& entry : gMissionEnvironment.missionCharacters) {
            const auto previous = beforeMissionCharacterPositions.find(entry.first);
            MeasureMissionTravel(entry.second,
                previous == beforeMissionCharacterPositions.end() ? nullptr : &previous->second,
                seconds, gMissionCharacterBlends[entry.first]);
        }
    }

    bool updateWorld(HWND hwnd, double frameTime, bool foreground, CSimulationTimer& simulationTimer);
    bool updatePlayer(HWND hwnd, double frameTime, bool pspControls, CSimulationTimer& simulationTimer);
};

#include "Pad.h"
#include "CutsceneVideo.h"
#include "ScriptBindings.h"
#include "World.h"
#include "Player.h"

static LRESULT processVcsFrame(HWND hwnd, UINT msg) {
    if((gLoading && !gPreparingScene) || gViewportFrameTickActive || gPreviewPaintActive) return 0;
    const double frameTime = FrameTimeSeconds();
    if (msg == WM_TIMER && gViewportFrameClockActive &&
        frameTime - gViewportPumpLastTime < 0.03) return 0;
    if(msg==WM_TIMER)SetTimer(hwnd,0x4C53u,
        gActive&&gPlayFrameMode==ePlayFrameMode::Fps30?33u:16u,nullptr);
    RECT frameBounds{};
    if (IsIconic(gMainWindow) || !IsWindowVisible(hwnd) || !GetClientRect(hwnd, &frameBounds) ||
        frameBounds.right <= frameBounds.left || frameBounds.bottom <= frameBounds.top) {
        CancelIdleCamera(gCamera,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ});
        gNativeTrafficLastTick = 0;
        gPlayerCameraLastTick = 0;
        gAnimLastTick = 0;
        gStoriesSkyLastTick = 0;
        return 0;
    }
    if (gActive && (gPlayFrameMode == ePlayFrameMode::Fps60Hz120||
        UnlimitedFrames()||(DebugFrameLimit()&&DebugRender.maxFPS>60))) {
        if(!SimulationFrameDue(gPlayNextSimulationTime,frameTime,
            SimulationFrameSeconds(gPlayFrameMode),gViewportLastFrameTime))return 0;
    } else {
        gPlayNextSimulationTime = 0.0;
    }
    const auto lastVisibleCamera=gCamera;
    CSimulationTimer simulationTimer(
        gFrameStageTraceEnabled && msg==kVcsViewportFrameMessage, gSimulationStages.session, &gSimulationStages);
    struct CFrameScope {
        CFrameScope() { gViewportFrameTickActive = true; }
        ~CFrameScope() { gViewportFrameTickActive = false; }
    } frameScope;
    gViewportLastFrameTime = frameTime;
    if (!gActive && gFrontendBootPending && gOpeningMovies.active()) {
        updateVcsController(!gDebugMenuOpen && GetForegroundWindow() == gMainWindow);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    updateVcsSkyFrame(frameTime);
    if(!gActive&&gBuildingSwapsApplied&&!resetVcsBuildingSwaps()) {
        gStatus=gMissionVm.diagnostic;
        setStatus(widen(gStatus));
        return 0;
    }
    const bool foreground=!gDebugMenuOpen&&!DebugFreeCamera()&&!gGameStart.pending() && GetForegroundWindow()==gMainWindow;
    const bool pspControls = updateVcsController(foreground);
    updateVcsCutsceneVideo();
    CGameFrame game;
    if (!game.updateWorld(hwnd, frameTime, foreground, simulationTimer)) return 0;
    if (!game.updatePlayer(hwnd, frameTime, pspControls, simulationTimer)) return 0;
    simulationTimer.switchTo(gSimulationStages.population);
    simulationTimer.switchTo(gSimulationStages.restart);
    updateVcsPlayerDeath();
    if(gActive&&!gRestartIntro&&UpdatePlayerDeathCamera(gCamera,
        gRuntime.playerRestart,lastVisibleCamera,gRuntime,gMissionEnvironment,
        {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},gPlayerHeading,gDtzArchive.nativeWorld())) {
        gPlayerCameraYaw=gCamera.yaw;
        gPlayerCameraPitch=gCamera.pitch;
        gRuntime.vehicleEffectsFirstPerson=false;
    }
    simulationTimer.switchTo(gSimulationStages.audio);
    playVcsRuntimeSounds();
    simulationTimer.switchTo(gSimulationStages.restart);
    PruneMissionRadarBlips(gMissionEnvironment,gMissionVm.vcs);
    if(gRestartIntro) {
        gRestartIntro=false;
        if(!restartVcsIntroMission()) {
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic=gStatus;
        }
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    }
    if(gActive) {
        CVector taxiPlayer{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
        std::string taxiError;
        if(!UpdateRestartTaxi(gRuntime,gMissionEnvironment,gNativeVehicles,
            gRuntime.restartTaxi,taxiPlayer,gPlayerHeading,taxiError)) {
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic=taxiError;
        }
        gPlayerWorldX=taxiPlayer.x;gPlayerWorldY=taxiPlayer.y;gPlayerWorldZ=taxiPlayer.z;
    }
    simulationTimer.switchTo(gSimulationStages.session);
    if(game.gameSceneAdvanced && gActive && gGameStart.pending()) {
        const bool restoring = gGameStart.restoring();
        gGameStart.afterSimulation(gMissionEnvironment,gCamera.initialized);
        if(!gGameStart.pending()) {
            gSpawnPoint={gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
            if (restoring) {
                std::string error;
                if (!LoadGameScene({gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},error)) {
                    gStatus="Could not prepare the saved location. "+error;
                    RecordGameStartFailure("Loading the saved location");
                    gFrontend=true;
                    gRuntime.paused=true;
                    gRuntime.pauseMenu=true;
                    gRetailFrontendWasOpen=false;
                    setStatus(widen(gStatus));
                }
            }
        }
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
}
