// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include "src/core/GamePath.h"
#include "src/core/CommandLine.h"
#include "src/peds/PedTravel.h"

#include "src/core/CrouchControls.h"
#include "src/vehicles/VehiclePaint.h"
#include "src/frontend/ExtendedTutorialText.h"
#include "src/peds/DismembermentRender.h"
#include "src/peds/WalkPartnerPose.h"
#include "src/renderer/FirstPersonBody.h"
#include "src/renderer/CharredPlayer.h"
#include "src/peds/RagdollRender.h"
#include "src/weapons/DeathGround.h"
#include "src/renderer/ActorShadow.h"
#include "src/renderer/DrawFlags.h"
#include "src/renderer/HUDFadeImgui.h"
#include "src/debug/DebugRoadProbes.h"
#include "src/core/CheatVisuals.h"
#include "src/peds/HeadCheats.h"
#include "src/debug/SimulationReport.h"
#include "src/renderer/effects/LavaLights.h"
#include "src/core/Surfaces.h"
#include "src/renderer/VehicleInputUI.h"
#include "src/peds/PedShadow.h"
#include "src/renderer/ShadowProjection.h"
#include "src/control/ServiceCrew.h"
#include "src/core/BackgroundPlayer.h"
#include "src/control/ScriptObject.h"
#include "src/text/UIUtf8.h"
#include "src/core/NativeDummyOwner.h"
#include "src/control/ScriptObjectContact.h"
#include "src/world/FerrisWheel.h"
#include "src/world/DotMatrixCatalogue.h"
#include "src/world/FerrisPlacement.h"
#include "src/control/ScriptWorld.h"
#include "src/core/HostQueries.h"
#include "src/control/Script.h"
#include "src/control/ScriptHost.h"
#include "src/modelinfo/ModelMaterials.h"
#include "src/modelinfo/RetailModelTextures.h"
#include "src/vehicles/VehicleSystems.h"
#include "src/world/SafehouseGarages.h"
#include "src/audio/ResprayDoor.h"
#include "src/modelinfo/ModelBounds.h"
#include "src/control/MissionVehicle.h"
#include "src/control/MissionVehicleTransform.h"
#include "src/vehicles/HelicopterCoordinates.h"
#include "src/core/RemoteCamera.h"
#include "src/control/CarGenerators.h"
#include "src/control/ScriptSound.h"
#include "src/audio/MissionAudioState.h"
#include "src/audio/PedContactAudio.h"
#include "src/audio/MeleeContactSound.h"
#include "src/audio/CarjackImpactAudio.h"
#include "src/audio/DismembermentAudio.h"
#include "src/audio/SeveredVoice.h"
#include "src/audio/VehicleDoorAudio.h"
#include "src/audio/VehicleTyreAudio.h"
#include "src/audio/radio/VehicleRadio.h"
#include "src/audio/CharacterSoundEvents.h"
#include "src/audio/VehicleEntryAudioEvents.h"
#include "src/audio/CarjackImpactAudio.h"
#include "src/audio/WaterCannonAudio.h"
#include "src/audio/PoliceHeliAudio.h"
#include "src/core/WorldDetail.h"
#include "src/core/WorldFrame.h"
#include "src/renderer/WorldSelection.h"
#include "src/renderer/DrawDistance.h"
#include "src/renderer/PlacementRange.h"
#include "src/renderer/SceneMaterials.h"
#include "src/renderer/WorldSubmission.h"
#include "src/renderer/RenderGeometryAOAsync.h"
#include "src/renderer/RenderGeometryAOSelection.h"
#include "src/renderer/GeometryAOBudget.h"
#include "src/animation/NativeUVAnimation.h"
#include "src/renderer/WorldAlpha.h"
#include "src/control/CompiledScriptBatches.h"
#include "src/world/NativePropVisibility.h"
#include <unordered_set>
#include "src/renderer/FramePacing.h"
#include "src/core/MessageFairness.h"
#include "src/debug/FrameTrace.h"
#include "src/frontend/LoadingScreen.h"
#include "src/frontend/GameStart.h"
#include "src/renderer/ShaderProfile.h"
#include "src/renderer/IvGrade.h"
#include "src/frontend/LoadingChapter.h"
#include "src/frontend/PSPMenuSettings.h"
#include "src/core/AreaNames.h"
#include "src/control/IntroMission.h"
#include "src/control/CutsceneArchivePaths.h"
#include "src/control/WindowsCutsceneClock.h"
#include "src/core/FileMgr.h"
#include "src/core/PlayerSpawn.h"
#include "src/core/FreeplayInitialization.h"
#include "src/control/EmpireEntities.h"
#include "src/control/ScriptStreaming.h"
#include "src/control/MissionGlobals.h"
#include "src/animation/PedAnimationDependency.h"
#include "src/renderer/C2dLights.h"
#include "src/renderer/AeroSurfaceSources.h"
#include "src/renderer/Directx11VolumeAPI.h"
#include "src/renderer/AeroSceneLights.h"
#include "src/renderer/AeroTrafficLights.h"
#include "src/renderer/effects/PickupVisual.h"
#include "src/modelinfo/NativeObjectAtomic.h"
#include "src/world/ObjectVisibility.h"
#include "src/weapons/WeaponVisuals.h"
#include "src/animation/CrouchPose.h"
#include "src/animation/ClimbVisualAlignment.h"
#include "src/peds/SACrouchMotion.h"
#include "src/peds/SADiving.h"
#include "src/animation/PlayerTurnBank.h"
#include "src/animation/CivilianAnimations.h"
#include "src/peds/SAClimbMotion.h"
#include "src/peds/ScriptedLook.h"
#include "src/peds/MissionGaze.h"
#include "src/control/ScriptAnimationFlags.h"
#include "src/core/Pad.h"
#include "src/core/PCShoulderButtons.h"
#include "src/core/PCInput.h"
#include "src/core/BikeControls.h"
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "src/audio/radio/UserTracks.h"
#include <windows.h>
#include "src/core/ControllerConfig.h"
#include "src/core/RetailPCCamera.h"
#include "src/frontend/RetailScreen.h"
#include <shlobj.h>
#include <dbghelp.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <wincodec.h>
#include <GL/gl.h>
#include "src/renderer/Antialiasing.h"
#include "src/renderer/DirectX.h"
#include "src/renderer/WorldAlphaGL.h"
#include "src/renderer/WorldGpuTimer.h"
#include "src/renderer/HeadFragmentGL.h"
#include "src/renderer/TextureUpload.h"
#include "src/renderer/ActorShadowState.h"
#include "src/renderer/NativeMarkerRender.h"
#include "src/renderer/PS2TextureUpload.h"
#include "src/renderer/PS2Lighting.h"
#include "src/renderer/PS2LocalLights.h"
#include "src/renderer/PS2Environment.h"
#include "src/renderer/ActorClip.h"
#include "src/renderer/PS2EnvironmentGL.h"
#include "src/renderer/PSPLighting.h"
#include "src/renderer/PSPLocalLights.h"
#include "src/vehicles/PSPVehicleLights.h"
#include "src/renderer/PSPTextureLOD.h"
#include "src/world/PSPModelLOD.h"
#include "src/world/PS2ModelLOD.h"
#include "src/renderer/PSPEnvironment.h"
#include "src/renderer/VehicleEnvironmentGL.h"
#include "src/renderer/VehicleEnvironmentScene.h"
#include "src/renderer/SideMirror.h"
#include "src/renderer/VehicleEnvironmentUI.h"
#include <imgui.h>
#include "src/extras/debugmenu.h"
#include "src/extras/DebugGame.h"
#include "src/extras/DebugGraphics.h"
#include <imgui_impl_win32.h>
#include <imgui_impl_opengl2.h>
#include "src/core/WorldNames.h"
#include "src/renderer/Gallery.h"
#include "src/frontend/Manual.h"
#include "src/renderer/GameMenu.h"
#include "src/renderer/PlayOptionsUI.h"
#include "src/renderer/RestartButton.h"
#include "src/frontend/TimeMenu.h"
#include "src/renderer/ImguiViewport.h"

static CVehicleEnvironmentState gVehicleEnvironment;
static CVehicleEnvironmentGlTarget gVehicleEnvironmentTarget;
static CVehicleEnvironmentGlTarget gWaterReflectionTarget,gDiffuseProbeTarget;
struct CMirrorCapture {
    VcsSideMirror::Surface glass;
    VcsSideMirror::Camera camera;
    VcsSideMirror::Matrix frame{};
    CVehicleEnvironmentState target;
    const CModelFile* model=nullptr;
    int owner=-1;
    unsigned side=0;
};
static std::array<CMirrorCapture,2> gSideMirrors;
static CVehicleEnvironmentState gWaterReflectionState;
static float gWaterReflectionHeight=0;
static std::array<float,16> gWaterReflectionMatrix{};

static void OpenGallery();

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

#include <algorithm>
#include <exception>
#include <array>
#include <cmath>
#include <chrono>
#include <future>
#include "src/renderer/ActorRayShadows.h"
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <cwchar>
#include <filesystem>
#include <exception>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include "src/audio/radio/RadioStations.h"
#include "src/audio/radio/RadioExtensions.h"
#include "src/core/RetailQuirks.h"
#include "src/weapons/WeaponAttachment.h"
#include "src/animation/SwimmingPose.h"
#include "src/animation/FallPose.h"
#include "src/animation/PedRoutinePose.h"
#include "src/animation/AimPose.h"
#include "src/animation/WeaponAnimationPolicy.h"
#include "src/core/Attachments.h"
#include "src/core/Attachment.h"
#include "src/peds/PedHit.h"
#include "src/vehicles/VehicleWheels.h"
#include "src/control/AmbientPlanes.h"
#include "src/renderer/DistantBoatsGL.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/VehicleEntry.h"
#include "src/animation/VehicleEntryPose.h"
#include "src/vehicles/HelicopterExit.h"
#include "src/vehicles/VehiclePassengers.h"
#include <sstream>
#include <string>
#include <tuple>
#include <thread>
#include <mutex>
#include <atomic>
#include <utility>
#include <vector>

#include "src/textures/Texture.h"
#include "src/streaming/DtzArchive.h"
#include "src/textures/NativeTexture.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/renderer/GraphicsSynthesizer.h"
#include "src/shaders/Shaders.h"
#include "ShaderSources.h"
#include "src/renderer/AeroMaterial.h"
#include "src/renderer/Skybox.h"
#include "src/renderer/FlameFractal.h"
#include "src/core/CTWEnvironment.h"
#include "src/leeds/ctw/CTWTimecycle.h"
#include "src/core/Water.h"
#include "src/modelinfo/PedTypes.h"
#include "src/text/Language.h"
#include <shlobj.h>
#include "src/streaming/Archive.h"
#include "src/renderer/WorldTexture.h"
#include "src/renderer/HDWorldTextures.h"
#include "src/renderer/ParticleRender.h"
#include "src/renderer/NativeParticleRender.h"
#include "src/renderer/SoftParticlesGL.h"
#include "src/renderer/ParticleWind.h"
#include "src/renderer/UltraLowParticleGL.h"
#include "src/renderer/UltraWaterParticles.h"
#include "src/renderer/UltraSparks.h"
#include "src/renderer/TransparentRender.h"
#include "src/renderer/SurfacesRender.h"
#include "src/renderer/IvRain.h"
#include "src/renderer/ViewerMapFade.h"
#include "src/renderer/BoatWaterStencil.h"
#include "src/renderer/SnowFootprintsRender.h"
#include "src/renderer/LandingPrintsRender.h"
#include "src/renderer/BulletTraceRender.h"
#include "src/renderer/AeroTraceVolume.h"
#include "src/renderer/AeroEmissionRender.h"
#include "src/renderer/AeroNeon.h"
#include "src/weapons/MuzzleFlash.h"
#include "src/renderer/RubbishRender.h"
#include "src/renderer/PickupRender.h"
#include "src/renderer/effects/PickupLight.h"
#include "src/weapons/WaterCannonMath.h"
#include "src/renderer/GpuTextureCache.h"
#include "src/renderer/SurfaceNormalGL.h"
static CSurfaceNormalGl gSurfaceNormals;
static void releaseAeroMaterialDetail(GLuint diffuse) {gSurfaceNormals.releaseMaterial(diffuse);}
#include "src/renderer/effects/BloodBorder.h"
#include "src/renderer/RoadSkidRender.h"
#include "src/renderer/RiderFlames.h"
#include "src/renderer/PS2PostfxGL.h"
#include "src/renderer/UnderwaterGL.h"
#include "src/renderer/FxaaGL.h"
#include "src/renderer/VehicleLightsRender.h"
#include "src/renderer/VehicleUnderglowRender.h"
#include "src/renderer/TextureQualityGL.h"
#include "src/control/ArmyTolerance.h"
#include "src/renderer/GraphicsQualityUI.h"
#include "src/renderer/UltraTemporalDx.h"
#include "src/renderer/effects/ScreenWaterEvents.h"
#include "src/frontend/WaterGui.h"
#include "src/renderer/Renderware.h"
#include "src/core/AtomicIo.h"
#include "src/media/Media.h"
#include "src/audio/GameAudio.h"
#include "src/audio/CutsceneSpeakers.h"
#include "src/audio/NativeSpeech.h"
#include "src/audio/CharacterSpeechHost.h"
#include "src/audio/GrappleAudio.h"
#include "src/animation/AnimManager.h"
#include "src/animation/AnimPose.h"
#include "src/animation/MobileAnim.h"
#include "src/peds/PlayerPed.h"
#include "src/vehicles/VCSBonusCars.h"
#include "src/renderer/HDWeapons.h"
#include "src/renderer/BlimpGL.h"
#include "src/renderer/HDPalmsGL.h"
#include "src/renderer/WeaponFinishGL.h"
#include "src/core/Camera.h"
#include "src/core/CameraProjection.h"
#include "src/core/CameraFOV.h"
#include "src/core/Game.h"
#include "src/animation/RiderPose.h"
#include "src/renderer/effects/NoWater.h"
#include "src/renderer/effects/LavaFire.h"
#include "src/renderer/effects/RetailGroundEffects.h"
#include "src/peds/ServiceAssets.h"
#include "src/peds/ServicePopulation.h"
#include "src/vehicles/VehicleSiren.h"
#include "src/control/Wanted.h"
#include "src/control/PoliceAssailant.h"
#include "src/peds/GangResponse.h"
#include "src/peds/Population.h"
#include "src/control/TrafficPopulation.h"
#include "src/control/Garages.h"
#include "src/core/DynamicPlacement.h"
#include "src/core/StaticPlacement.h"
#include "src/core/ObjectVisibility.h"
#include "src/weapons/Weapon.h"
#include "src/audio/Sdt.h"
#include "src/audio/NativeAudio.h"
#include "src/renderer/DrawHud.h"
#include "src/renderer/WeaponIconColorUI.h"
#include "src/modelinfo/Frontend.h"
#include "src/control/Empire.h"
#include "src/control/ScriptGame.h"
#include "src/renderer/Radar.h"
#include "src/renderer/MissionMarkerPriority.h"
#include "src/renderer/MissionWorldMarkers.h"
#include "src/renderer/NativeMarkerMesh.h"
#include "src/control/IntroWorldStreaming.h"
#include "src/debug/SceneryLog.h"
#include "src/core/NativeSceneryVisibility.h"
#include "src/control/RunningScript.h"
#include "src/control/ScriptCamera.h"
#include "src/peds/WaitAnimation.h"
#include "src/peds/PedWaterMotion.h"
#include "src/control/ScriptVehicleAnimation.h"
#include "src/animation/VehicleCarjackAnimation.h"
#include "src/vehicles/VehiclePoseQuery.h"
#include "src/vehicles/VehicleVictimRecovery.h"
#include "src/vehicles/VehicleBailout.h"
#include "src/vehicles/VehicleTasks.h"
#include "src/peds/PedAppearance.h"
#include "src/control/TheScripts.h"
#include "src/text/UnicodeFont.h"
#include "src/audio/AudioOutput.h"
#include "src/save/Save.h"
#include "src/save/PS2Save.h"
#include "src/core/Pickups.h"
#include "src/animation/CutsceneMgr.h"
#include "src/renderer/SceneInterior.h"
#include "src/animation/MocapArchive.h"
#include "src/renderer/Renderer.h"
#include "src/core/Sky.h"
#include "src/control/scm/ScriptFile.h"
#include "src/text/Text.h"
#include "src/text/GameText.h"
#include "src/renderer/HUDNames.h"
#include "src/renderer/HUDGeometry.h"
#include "src/renderer/ActorDrawCache.h"
#include "WicImage.h"
#include "Resource.h"
#include "src/audio/ProgramAudio.h"
#include "src/frontend/CreditsVisuals.h"
#include "AudioSession.h"

#pragma comment(lib, "Comctl32.lib")
#pragma comment(lib, "Comdlg32.lib")
#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Opengl32.lib")
#pragma comment(lib, "Gdi32.lib")
#pragma comment(lib, "Dwmapi.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Advapi32.lib")

#pragma comment(lib, "Winmm.lib")

static void* gEmergencyMemory=nullptr;
[[noreturn]] static void FatalMemoryError() noexcept;
static std::atomic<const char*> gCrashStage{"Program initialization"};
static constexpr const char* gAudioRevision="2026-11-02-windows-session-routing";
static std::string gAudioPanelStatus;
static std::string gAudioBuildReport;

static void RecordProgramAudio(const std::string& message) {
    OutputDebugStringA(("reVCS audio: " + message + "\n").c_str());

    const DWORD required = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (required < 2 || required > 32768) return;

    std::wstring appData(required, L'\0');
    const DWORD copied = GetEnvironmentVariableW(L"LOCALAPPDATA", appData.data(), required);
    if (copied == 0 || copied >= required) return;
    appData.resize(copied);

    std::error_code fileError;
    const std::filesystem::path directory = std::filesystem::path(appData) / L"reVCS";
    std::filesystem::create_directories(directory, fileError);
    if (fileError) return;

    std::ofstream output(directory / L"program_audio.log", std::ios::app);
    if (!output) return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    output << time.wYear << '-' << time.wMonth << '-' << time.wDay << ' '
           << time.wHour << ':' << time.wMinute << ':' << time.wSecond
           << " | " << message << '\n';
}

static std::filesystem::path AudioOutputPreferencePath(bool createDirectory) {
    const DWORD required=GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0);
    if(required<2||required>32768)return {};
    std::wstring directory(required,L'\0');
    const DWORD copied=GetEnvironmentVariableW(L"LOCALAPPDATA",directory.data(),required);
    if(!copied||copied>=required)return {};
    directory.resize(copied);
    const auto folder=std::filesystem::path(directory)/L"reVCS";
    if(createDirectory) {
        std::error_code error;
        std::filesystem::create_directories(folder,error);
        if(error)return {};
    }
    return folder/L"audio_output.ini";
}

static bool AudioDeviceNameWide(const std::string& name,std::wstring& result) {
    result.clear();
    if(name.empty())return true;
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0);
    if(count<=0)return false;
    result.resize(size_t(count));
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),result.data(),count)==count;
}

static bool saveVcsAudioOutputPreference(const std::string& name,std::string& error) {
    const auto path=AudioOutputPreferencePath(true);
    std::wstring wide;
    if(path.empty()||!AudioDeviceNameWide(name,wide)) {
        error="The audio output preference could not be saved.";
        return false;
    }
    std::error_code fileError;
    const bool exists=std::filesystem::exists(path,fileError);
    if(fileError) {
        error="The audio output preference file could not be inspected: "+fileError.message();
        return false;
    }
    if(!exists) {
        std::ofstream preferences(path,std::ios::binary);
        const char marker[]={char(0xFF),char(0xFE)};
        preferences.write(marker,sizeof(marker));
        preferences.close();
        if(!preferences) {
            error="The Unicode audio output preference file could not be created.";
            return false;
        }
    }
    if(!WritePrivateProfileStringW(L"Audio",L"OutputDevice",wide.c_str(),path.c_str())) {
        error="Saving the audio output preference failed (Windows error "+std::to_string(GetLastError())+").";
        return false;
    }
    error.clear();return true;
}

static void loadVcsAudioOutputPreference() {
    const auto path=AudioOutputPreferencePath(false);
    if(path.empty())return;
    wchar_t name[4096]{};
    const DWORD count=GetPrivateProfileStringW(L"Audio",L"OutputDevice",L"",name,DWORD(std::size(name)),path.c_str());
    if(count>=std::size(name)-1) {
        RecordProgramAudio("Saved audio output name is too long; using Windows default.");
        return;
    }
    const std::string device=WindowsAudio::utf8(std::wstring(name,count));
    std::string error;
    if(!CAudioMixer::selectOutputDevice(device,error))
        RecordProgramAudio("Saved audio output selection failed: "+error);
    else RecordProgramAudio("Preferred audio output: "+(device.empty()?"Windows default":device));
}

static void recordVcsAudioBuild() {
    std::ostringstream report;
    report<<"Audio build: "<<gAudioRevision;
    std::wstring executable(32768,L'\0');
    const DWORD count=GetModuleFileNameW(nullptr,executable.data(),DWORD(executable.size()));
    if(count&&count<executable.size()) {
        executable.resize(count);
        report<<"\nExecutable: "<<WindowsAudio::utf8(executable);
        HANDLE file=CreateFileW(executable.c_str(),FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file!=INVALID_HANDLE_VALUE) {
            FILETIME written{};SYSTEMTIME time{};
            if(GetFileTime(file,nullptr,nullptr,&written)&&FileTimeToSystemTime(&written,&time))
                report<<"\nExecutable modified UTC: "<<time.wYear<<'-'<<time.wMonth<<'-'<<time.wDay<<' '<<
                    time.wHour<<':'<<time.wMinute<<':'<<time.wSecond;
            else report<<"\nExecutable timestamp failed: "<<GetLastError();
            CloseHandle(file);
        } else report<<"\nExecutable attributes failed: "<<GetLastError();
    } else report<<"\nExecutable path failed: "<<GetLastError();
    gAudioBuildReport=report.str();
    RecordProgramAudio(gAudioBuildReport);
}

static std::string narrow(const std::wstring& text);

#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_INFO_LOG_LENGTH
#define GL_INFO_LOG_LENGTH 0x8B84
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif
#ifndef DWMWA_COLOR_DEFAULT
#define DWMWA_COLOR_DEFAULT 0xFFFFFFFF
#endif

typedef char GLchar;
typedef GLuint (APIENTRY *PFNGLCREATESHADERPROC)(GLenum type);
typedef void (APIENTRY *PFNGLSHADERSOURCEPROC)(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length);
typedef void (APIENTRY *PFNGLCOMPILESHADERPROC)(GLuint shader);
typedef void (APIENTRY *PFNGLGETSHADERIVPROC)(GLuint shader, GLenum pname, GLint* params);
typedef void (APIENTRY *PFNGLGETSHADERINFOLOGPROC)(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
typedef void (APIENTRY *PFNGLDELETESHADERPROC)(GLuint shader);
typedef GLuint (APIENTRY *PFNGLCREATEPROGRAMPROC)();
typedef void (APIENTRY *PFNGLATTACHSHADERPROC)(GLuint program, GLuint shader);
typedef void (APIENTRY *PFNGLLINKPROGRAMPROC)(GLuint program);
typedef void (APIENTRY *PFNGLGETPROGRAMIVPROC)(GLuint program, GLenum pname, GLint* params);
typedef void (APIENTRY *PFNGLGETPROGRAMINFOLOGPROC)(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
typedef void (APIENTRY *PFNGLDELETEPROGRAMPROC)(GLuint program);
typedef void (APIENTRY *PFNGLUSEPROGRAMPROC)(GLuint program);
typedef GLint (APIENTRY *PFNGLGETUNIFORMLOCATIONPROC)(GLuint program, const GLchar* name);
typedef void (APIENTRY *PFNGLUNIFORM1IPROC)(GLint location, GLint v0);
typedef void (APIENTRY *PFNGLUNIFORM1FPROC)(GLint location, GLfloat v0);
typedef void (APIENTRY *PFNGLUNIFORM2FPROC)(GLint location, GLfloat v0, GLfloat v1);
typedef void (APIENTRY *PFNGLUNIFORM3FPROC)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);
typedef void (APIENTRY *MultiTexCoord2fProc)(GLenum texture, GLfloat u, GLfloat v);
typedef void (APIENTRY *VcsClientActiveTextureProc)(GLenum texture);

#define ID_OPTIONS_VICE_CITY_CHASE_CAMERA 31308
#define ID_VIEW_RENDER_STORIES 1032
#define ID_VIEW_RENDER_TEXTURED 1033
#define ID_VIEW_RENDER_SOLID 1034
#define ID_VIEW_RENDER_WIREFRAME 1035
#define WM_REVCS_SCRIPT_FINISHED (WM_APP + 44)
#define ID_VIEW_PLAY_TEST 2303
#define ID_PREVIEW 2003

static HINSTANCE gInstance = nullptr;
static HWND gMainWindow = nullptr;
static HWND gPreview = nullptr;
static HWND gRenderPieWindow = nullptr;
static HMENU gCameraOptionsMenu = nullptr;
static bool gDisableStartupIntro = false;
static bool gStartupGraphicsPending = true;
static bool gSafeGraphicsStartup = false;
static bool gAdvancedDx11Gameplay = true;
static HMENU gShaderMenu = nullptr;
static bool gEyeFriendlyPaneBackground = true;
static HBRUSH gPaneBackgroundBrush = nullptr;
static HBRUSH gMenuBackgroundBrush = nullptr;
static std::wstring gStatusText;

static COLORREF FrameBackgroundColor() {
    return gEyeFriendlyPaneBackground ? RGB(14, 15, 19) : RGB(213, 229, 243);
}


enum class eSourcePlatform { None, Pc, Ps2, Psp, Mobile };

static CDtzArchive gDtzArchive;
static CModelFile gModelFile;
static CGraphicsSynthesizer gOpenGlRenderer;
static revcs_ctw::PspTimecycle gCtwRenderTimecycle;
static int gCtwRenderProfile = 0;
static bool gCtwWetSurfaces = true;
static float gCtwSpecularStrength = 0.0f;
static float gCtwRoughness = 0.35f;
static bool gModelDualTextureEnabled = false;
static GLuint gModelDualTextureId = 0;
static int gModelDualTextureMode = 1;
static bool gModelDualTextureSecondUv = true;
static float gModelDualTextureStrength = 1.0f;
static float gModelDualTextureScale[2] = {1.0f, 1.0f};
static GLuint gCtwShaderProgram = 0;
static std::string gCtwShaderError;
static CArchiveBrowser gArchiveBrowser;
struct CAreaArchive {
    std::wstring name;
    std::unique_ptr<CArchiveBrowser> browser;
    std::wstring loadError;
};
static std::vector<CAreaArchive> gAreaArchives;
static CNativeSceneryReport gNativeSceneryReport;
static uint64_t gGraphicsRevision = 0;
static HdPalmGraphics::Resources gHdPalms;
static VcsWeaponFinishDraw::Resources gWeaponFinish;
static void synchronizeVcsNativeScenery();
static std::wstring gNativeSceneryStatus;
static uint64_t gDtzWorldTextureGeneration = 1;

static int gActiveAreaArchive = -1;
static double gAnimLastTick = 0;

enum class eOpenGlRenderMode { Stories, Textured, Solid, Wireframe };
static eOpenGlRenderMode gOpenGlRenderMode = eOpenGlRenderMode::Stories;
static bool gOpenGlShowGrid = false;
static bool gOpenGlShowBounds = false;

enum eRenderPieCommand : UINT {
    ID_RENDER_PIE_STORIES = 50001,
    ID_RENDER_PIE_SOLID,
    ID_RENDER_PIE_TEXTURED,
    ID_RENDER_PIE_WIREFRAME
};
static bool gOpenGlShow2dfxLights = true;
static GLuint gStoriesShaderProgram = 0;
static bool gStoriesShaderTried = false;
struct CShaderProgram {
    GLuint program=0;
    bool tried=false,ready=false;
    std::string status;
};
static std::array<CShaderProgram,41> gStoriesShaderPrograms;
static bool gAeroEnabled=false,gNeoEnabled=false;
static constexpr bool gExtendedAndSaFeatures=false;
static GLfloat gStoriesView[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
static int gStoriesConsoleProfile=2;
static float gAeroGloss=0.12f;
#include "src/renderer/AeroQuality.h"
#include "src/renderer/ActorNormalMap.h"
#include "src/renderer/UltraMaterial.h"
#include "src/renderer/UltraProbe.h"
#include "src/renderer/UltraCloudShadow.h"
static int gAeroQuality=2;
static double gFrameSimulationMilliseconds=0.0,gFrameRenderMilliseconds=0.0;
static bool gFrameStageTraceEnabled=false;
static CWorldGpuTimer gWorldGpuTimer;
static bool gFrameTraceCommandLine=false;
static CSimulationStages gSimulationStages;
static CFrameTraceStages gFrameTraceLastComplete;
static bool gFrameTracePreviousValid=false;
static CFrameTraceStages gFrameTraceStages;

static bool gStoriesShaderReady = false;
static std::string gStoriesShaderStatus;
static CSky gStoriesSky;
static std::vector<CC2dPointLight> gPspPointLights;
static CPs2PointLights gPs2PointLights;
static std::vector<CVcsPickupVisual> gVcsPickupVisuals;
static uint32_t gPickupVisualRandomState=180371;
static GLuint gPspEnvironmentTexture=0;
static bool gPspEnvironmentReady=false;
static float gPspEnvironmentStrength=1.0f;
static std::string gPspEnvironmentDiagnostic;
static GLuint gPs2EnvironmentTexture=0;
static Ps2EnvironmentGl gPs2EnvironmentRenderer;
static PspEnvironmentGl gPspEnvironmentRenderer;
static bool gPs2EnvironmentReady=false;
static double gPs2EnvironmentCaptureMilliseconds=0.0;
static int gPs2EnvironmentProfile=-1;
static std::string gPs2EnvironmentDiagnostic;
static void captureVcsPs2Environment();
static std::string gStoriesSkyDataStatus;
static double gStoriesSkyLastTick = 0;

static PFNGLCREATESHADERPROC pglCreateShader = nullptr;
static PFNGLSHADERSOURCEPROC pglShaderSource = nullptr;
static PFNGLCOMPILESHADERPROC pglCompileShader = nullptr;
static PFNGLGETSHADERIVPROC pglGetShaderiv = nullptr;
static PFNGLGETSHADERINFOLOGPROC pglGetShaderInfoLog = nullptr;
static PFNGLDELETESHADERPROC pglDeleteShader = nullptr;
static PFNGLCREATEPROGRAMPROC pglCreateProgram = nullptr;
static PFNGLATTACHSHADERPROC pglAttachShader = nullptr;
static PFNGLLINKPROGRAMPROC pglLinkProgram = nullptr;
static PFNGLGETPROGRAMIVPROC pglGetProgramiv = nullptr;
static PFNGLGETPROGRAMINFOLOGPROC pglGetProgramInfoLog = nullptr;
static PFNGLDELETEPROGRAMPROC pglDeleteProgram = nullptr;
static PFNGLUSEPROGRAMPROC pglUseProgram = nullptr;
static PFNGLGETUNIFORMLOCATIONPROC pglGetUniformLocation = nullptr;
static PFNGLUNIFORM1IPROC pglUniform1i = nullptr;
static PFNGLUNIFORM1FPROC pglUniform1f = nullptr;
static PFNGLUNIFORM2FPROC pglUniform2f = nullptr;
static PFNGLUNIFORM3FPROC pglUniform3f = nullptr;
using UniformMatrix4fvProc=void(APIENTRY*)(GLint,GLsizei,GLboolean,const GLfloat*);
static UniformMatrix4fvProc pglUniformMatrix4fv=nullptr;
static PFNGLACTIVETEXTUREPROC pglActiveTexture = nullptr;
using PatchParameteriProc = void (APIENTRY*)(GLenum, GLint);
static PatchParameteriProc pglPatchParameteri = nullptr;
static bool gAeroTessellationActive = false;
static MultiTexCoord2fProc pglMultiTexCoord2f = nullptr;
static VcsClientActiveTextureProc pglClientActiveTexture = nullptr;

struct CModelTextureRegion {
    std::string name;
    int sourceIndex = -1;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 1.0f;
    float v1 = 1.0f;
    std::vector<RgbaMipLevel> mipLevels;
    std::vector<uint8_t> ps2Alpha;
    bool ps2FiveBitColor=false;
    bool pspRaster=false;
    bool pspClampU=false;
    bool pspClampV=false;
};

struct CVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

static CSkyRotation skyRotationFromModelRotation(const CQuat& rotation) {
    return {rotation.w, rotation.x, rotation.y, rotation.z};
}

static CQuat quatNormalize(CQuat q) {
    float lenSq = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
    if (lenSq < 0.00000001f) lenSq = 0.00000001f;
    float len = std::sqrt(lenSq);
    q.w /= len;
    q.x /= len;
    q.y /= len;
    q.z /= len;
    return q;
}

static void glMultModelQuat(const CQuat& q) {
    CQuat n = quatNormalize(q);
    float xx = n.x * n.x;
    float yy = n.y * n.y;
    float zz = n.z * n.z;
    float xy = n.x * n.y;
    float xz = n.x * n.z;
    float yz = n.y * n.z;
    float wx = n.w * n.x;
    float wy = n.w * n.y;
    float wz = n.w * n.z;
    GLfloat m[16] = {
        1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz),        2.0f * (xz - wy),        0.0f,
        2.0f * (xy - wz),        1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx),        0.0f,
        2.0f * (xz + wy),        2.0f * (yz - wx),        1.0f - 2.0f * (xx + yy), 0.0f,
        0.0f,                    0.0f,                    0.0f,                    1.0f
    };
    glMultMatrixf(m);
}

static HGLRC gOpenGlContext = nullptr;
static bool gOpenGlReady = false;
static GLuint gArchiveTexturePreviewId = 0;
static int gArchiveTexturePreviewIndex = -1;
static uint32_t gArchiveTexturePreviewHeaderOffset = 0;
static int gArchiveTexturePreviewWidth = 0;
static int gArchiveTexturePreviewHeight = 0;
static CQuat gModelViewRotation = {};
static float gModelDistance = 3.5f;
static bool gFullMapDetail = false;
static CViewerCoarseLayers gViewerCoarseLayers;
static float gModelPanX = 0.0f;
static float gModelPanY = 0.0f;
enum class ePrelightViewMode { Combined, Raw, Off };
static ePrelightViewMode gPrelightViewMode = ePrelightViewMode::Combined;

static enum class eMode { Empty, TextureArchive, DtzArchive, ModelFile, WblFile, ArchiveFile, AnimFile, ScmFile, MediaFile, GxtFile, DataFile, CtwPakFile, CtwWadFile } gMode = eMode::Empty;
static int gSelectedIndex = -1;

enum class eTreeKind {
    None,
    Texture,
    DtzOverview,
    DtzHeader,
    DtzResourceHint,
    DtzSectorRecord,
    DtzDirEntry,
    DtzDataBlock,
    DtzDataField,
    DtzLeeds2dfx,
    DtzLeeds2dfxWorld,
    DtzFindResult,
    DtzArea,
    DtzAreaReturn,
    ModelField,
    ModelBone,
    ModelPrelight,
    WblOverview,
    WblSection,
    WblMesh,
    WblBox,
    CtwPakOverview,
    CtwCityOverview,
    CtwPakResource,
    CtwPakIndexRange,
    CtwWadOverview,
    CtwWadResource,
    ArchiveEntry,
    ArchiveMeshResource,
    ArchivePlacement,
    ArchiveTextureResource,
    ArchiveDirectTexture,
    ArchiveAnimationResource,
    AnimOverview,
    AnimClip,
    AnimTrack,
    AnimField,
    AnimString,
    DataOverview,
    DataRow,
    DataField,
    GxtOverview,
    GxtTable,
    GxtEntry,
    ScmOverview,
    ScmSource,
    ScmMission,
    MediaOverview,
    MediaClip,
    AnalyzeGraphNode,
    AnalyzeGraphBack,
    ModelDffGraphNode
};

static eTreeKind gSelectedKind = eTreeKind::None;

enum class DtzEmbeddedPreviewKind {
    None,
    TextureArchive,
    ModelFile
};

static DtzEmbeddedPreviewKind gDtzEmbeddedPreviewKind = DtzEmbeddedPreviewKind::None;

static bool gArchiveViewFocusActive = false;
static int gArchiveSoloResourceId = -1;
static float gArchiveViewFocusX = 0.0f;
static float gArchiveViewFocusY = 0.0f;
static float gArchiveViewFocusZ = 0.0f;
static float gArchiveViewFocusSpan = 1.0f;
static bool gPlayerCameraEnabled = false;
static bool gCollisionWireframeEnabled = false;
static bool gNativePathsVisible = false;
static bool gDebugBoundingSpheres = false;
static bool gDebugRoadProbes = false;
static int gCollisionSurfaceFilter = -1;
static bool gCollisionShowThroughGeometry = false;
static bool gNativePedestriansEnabled = true;
static bool gNativeVehiclesEnabled = true;
static std::vector<CTrafficActor> gNativePedestrians;
static std::vector<CTrafficActor> gNativeVehicles;
static double gNativeTrafficLastTick = 0;
static double gMissionMillisecondsRemainder = 0;
static float gPlayerWorldX = 0.0f;
static float gPlayerWorldY = 0.0f;
static float gPlayerWorldZ = 0.0f;
static float gPlayerCameraYaw = 0.0f;
static float gPlayerCameraPitch = 15.0f;
static double gPlayerCameraLastTick = 0;
static bool gActive = false;
static uint32_t gWorldLevel=0;
static bool gGameMode = false;
static bool gFrontend=false;
static bool gFrontendBootPending=false;
static bool gFrontendAssetsReady=false;
static bool gWaitForInputRelease=false;
static ULONGLONG gMenuInputEnabledAt=0;
static CDisplaySettings gDisplaySettings;
static CHdWorldTextures gHdWorldTextures;
static const CDirectTextureResource* HdWorldTexture(const CDirectTextureResource* native) {
    return gHdWorldTextures.select(native,gDtzArchive.gameVariant()==eDtzGameVariant::Vcs,
        gDtzArchive.isPsp(),false);
}
static CTextureQualityGl gTextureQuality;
static CFxaaGl gFxaa;
static bool GraphicsQualityProfile() {
    return gStoriesConsoleProfile==2||gNeoEnabled||gAeroEnabled;
}
static void applyVcsMaterialTextureQuality() {
    if(!VcsDx::active())gTextureQuality.applyBoundMaterial(
        gDisplaySettings.graphicsQuality,
        gOpenGlRenderMode==eOpenGlRenderMode::Stories&&GraphicsQualityProfile(),
        wglGetCurrentContext());
}
static void applyVcsMaterialTextureQuality(const CDirectTextureResource* texture) {
    if (!texture) {
        applyVcsMaterialTextureQuality();
        return;
    }
    if (VcsDx::active()) return;
    const bool targetProfile = gOpenGlRenderMode == eOpenGlRenderMode::Stories &&
        GraphicsQualityProfile();
    const size_t mipCount = targetProfile ?
        AuthoredMipCount(texture->width, texture->height, texture->mipLevels) : 0;
    gTextureQuality.applyMaterial(gDisplaySettings.graphicsQuality,
        targetProfile, wglGetCurrentContext(), mipCount);
}
static float WorldAnisotropy() {
    if(VcsDx::active())return 0.0f;
    const float maximum=gTextureQuality.maximumAnisotropy(wglGetCurrentContext());
    if(maximum<=1.0f)return 0.0f;
    return RequestedAnisotropy(gDisplaySettings.graphicsQuality,
        gOpenGlRenderMode==eOpenGlRenderMode::Stories&&GraphicsQualityProfile(),maximum);
}
static bool drawVcsAdvancedGraphicsOptions() {
    const float maximum=VcsDx::active()?VcsDx::maximumAnisotropy():
        gTextureQuality.maximumAnisotropy(wglGetCurrentContext());
    return VcsDrawGraphicsAdvancedOptions(gDisplaySettings.graphicsQuality,maximum,
        GraphicsQualityProfile(),VcsDx::active()?std::string{}:gFxaa.status());
}
static constexpr bool MatrixBulletTrailsEnabled() {return false;}
static CGameMenu gGameMenu;
static CViewRectangle GameView(int width,int height) {
    const int requested = gActive ? int(gDisplaySettings.aspectRatio) :
        VcsRetailScreen::Automatic;
    const int resolved = VcsRetailScreen::resolvedAspectMode(
        requested, gActive, gDtzArchive.isPsp());
    return FitView(width,height,eAspectRatio(resolved));
}

static bool NativePs2WidescreenCrop() {
    return VcsRetailScreen::hasNativePs2WidescreenCrop(
        int(gDisplaySettings.aspectRatio), gActive, gDtzArchive.isPsp());
}
static bool MouseInGameView(HWND window) {
    POINT point{};RECT bounds{};
    if(!GetCursorPos(&point)||!ScreenToClient(window,&point)||!GetClientRect(window,&bounds))return false;
    return GameView(int(bounds.right-bounds.left),int(bounds.bottom-bounds.top)).contains(float(point.x),float(point.y));
}
#include "src/core/RageOrbit.h"
static VcsMovement::Orbit gRageOrbit;
static bool gPcAimMouseActive=false;
static bool gToolbarMouse=false;
static bool gRecaptureClick=false;
static bool DearImGuiFullWorkspace();
struct COrbitPointer {
    LONG x=0,y=0;
    ULONGLONG lastMotion=0;
    bool reachesToolbar(POINT center,POINT pointer,RECT bounds,LONG menuHeight,ULONGLONG now) {
        const LONG dx=pointer.x-center.x,dy=pointer.y-center.y;
        if(!dx&&!dy)return false;
        if(!lastMotion||now-lastMotion>350) {
            x=center.x;
            y=center.y;
        }
        lastMotion=now;
        x=std::clamp(x+dx,bounds.left,bounds.right-1);
        y=std::min(center.y,y+dy);
        return y<bounds.top+menuHeight;
    }
};
static COrbitPointer gOrbitPointer;
static POINT gPcAimMouseRestore{};
static POINT gPcAimMouseCenter{};
static void ReadPcAimMouse(HWND window,bool enabled,CCameraInput& input,bool orbit=false) {
    if(!enabled||(DebugRender.enabled&&!DebugRender.mouseCam)) {
        if(!gPcAimMouseActive)return;
        gPcAimMouseActive=false;
        gOrbitPointer={};
        if(GetCapture()==window)ReleaseCapture();
        ShowCursor(TRUE);
        if(GetForegroundWindow()==GetAncestor(window,GA_ROOT))
            SetCursorPos(gPcAimMouseRestore.x,gPcAimMouseRestore.y);
        return;
    }
    POINT pointer{};RECT bounds{};
    if(!GetCursorPos(&pointer)||!GetClientRect(window,&bounds))return;
    const auto view=GameView(int(bounds.right-bounds.left),int(bounds.bottom-bounds.top));
    if(view.width<=0||view.height<=0)return;
    POINT center{view.x+view.width/2,view.y+view.height/2};
    if(!ClientToScreen(window,&center))return;
    if(!gPcAimMouseActive) {
        gPcAimMouseRestore=pointer;gPcAimMouseActive=true;
        SetCapture(window);ShowCursor(FALSE);
    } else {
        if(orbit&&DearImGuiFullWorkspace()&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000)) {
            POINT origin{};
            if(ClientToScreen(window,&origin)) {
                OffsetRect(&bounds,origin.x,origin.y);
                const LONG height=std::max(1L,LONG(ImGui::GetFrameHeight()));
                if(gOrbitPointer.reachesToolbar(gPcAimMouseCenter,pointer,bounds,height,GetTickCount64())) {
                    gToolbarMouse=true;
                    gPcAimMouseRestore={gOrbitPointer.x,bounds.top+height/2};
                    ReadPcAimMouse(window,false,input);
                    return;
                }
            }
        } else gOrbitPointer={};
        const float dx=float(pointer.x-gPcAimMouseCenter.x);
        const float dy=float(pointer.y-gPcAimMouseCenter.y);
        if(orbit) {
            input.yawDelta-=dx*.135f;
            input.pitchDelta+=dy*.116f;
        } else {
            input.yawDelta=-dx*.16f;
            input.pitchDelta=dy*.16f;
        }
    }
    gPcAimMouseCenter=center;
    SetCursorPos(center.x,center.y);
}
static CController gController;
static bool gRemapOpen=false;
static float gMusicVolume=1.0f;
static float gSfxVolume=1.0f;
static bool gInvertLook=false;
static CVcsPspMenuSettings gPspMenuSettings;
static bool HasSavedGame(bool vcs);
static bool gRestartIntro = false;
static bool gLoading = false;
static HWND gLoadingPanel = nullptr;
static CGameStart gGameStart;
static bool gPreparingScene = false;
static bool gGameStartQueued = false;
static CDebugMenu gDebugMenu;
static bool gDebugMenuOpen = false;
static CGame gRuntime;
static CTaillightTrails gTaillightTrails,gHeadlightTrails;
static bool gInvertedMapOption = false;
#include "src/renderer/MeshEffectsUI.h"
#include "src/renderer/WaterReaction.h"
#include "src/renderer/WaterSpectrum.h"
#include "src/renderer/WaterReflection.h"
#include "src/renderer/BoxLines.h"
static CMeshEffects gMeshEffects;
static CWorldNameHud gWorldNames;

static ePlayFrameMode gPlayFrameMode = ePlayFrameMode::Fps60;
static double gPlayNextSimulationTime = 0.0;

static bool DebugFreeCamera() {
    return gActive&&DebugRender.enabled&&DebugRender.freeCam;
}

static bool DebugFrameLimit() {
    return gActive&&DebugRender.enabled&&DebugRender.limitChanged;
}

static bool UnlimitedFrames() {
    return DebugFrameLimit()?!DebugRender.frameLimiter:
        gActive&&gDisplaySettings.disableFrameLimiter;
}

static double ViewportFrameSeconds() {
    if (!gActive) return 1.0 / 60.0;
    if(DebugFrameLimit())return DebugRender.frameLimiter?1.0/std::clamp(DebugRender.maxFPS,1,1000):0.0;
    return PresentationFrameSeconds(gPlayFrameMode,gDisplaySettings.disableFrameLimiter);
}
static std::filesystem::path UserFilesDirectory(bool vcs);
static void RetailFrontendPreferences(bool save);
static std::filesystem::path ControlsDirectory() {
    const std::filesystem::path preferencePath = AudioOutputPreferencePath(false);
    return preferencePath.empty() ? std::filesystem::path{} : preferencePath.parent_path();
}
static std::filesystem::path OldUserFilesDirectory(bool vcs);
static std::wstring executableDirectory() {
    std::vector<wchar_t> buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), DWORD(buffer.size()));
    if (length == 0 || length >= buffer.size()) return L"";
    return std::filesystem::path(std::wstring(buffer.data(), length)).parent_path().wstring();
}
static CRetailHudAssets gHudAssets;
static std::vector<CGameModel> gPedestrianAssets, gVehicleAssets;
static std::vector<CGameModel> gAmbientPlaneAssets;
static std::string gAmbientPlaneStatus;
static std::vector<std::array<uint8_t,3>> gClothingPalette, gCarPalette;
static bool gJumpHeld = false, gVehicleKeyPressed = false;
static CVehicleInteractionButton gVehicleButton;
static CPcActionButton gWeaponSwitch, gReload;
static CPcActionButton gDriveByLeft, gDriveByRight, gNextRadioStation;

static void SuspendWeaponKeys() {
    gWeaponSwitch.suspend();
    gReload.suspend();
    gDriveByLeft.suspend();
    gDriveByRight.suspend();
    gNextRadioStation.suspend();
}
static bool gAttackHeld = false;
static bool gTargetHeld=false,gReloadHeld=false,gViewHeld=false;
static uint32_t gPlayerShotSeen=0;
static std::vector<uint32_t> gPedShotSeen;
static CHdWeapons gHdWeapons;
static std::vector<CGameModel> gWeaponAssets;
static std::string gWeaponStatus;
static CVector gSpawnPoint;
static CMediaFile gSoundPlayer;
static std::unique_ptr<CMediaFile> gRadioPlayer=std::make_unique<CMediaFile>();
struct CRadioLoad {
    std::mutex mutex;
    std::unique_ptr<CMediaFile> player;
    std::shared_ptr<std::atomic<bool>> cancelled=std::make_shared<std::atomic<bool>>(false);
    std::string error,name;
    bool ready=false;
    bool restartedFromBeginning=false;
};
static std::shared_ptr<CRadioLoad> gRadioLoad;
static void cancelVcsRadioLoad() {
    if(gRadioLoad)gRadioLoad->cancelled->store(true,std::memory_order_release);
    gRadioLoad.reset();
}
static std::vector<std::wstring> gRadioTracks;
static std::wstring gPoliceRadioPath;
static std::vector<CRadioStationInfo> gRadioStations;
static size_t gRadioStation=0;
static CRadioBroadcast gRadioBroadcast;
static int gBroadcastChannel=-1;
static int gRadioBulletinStream=-1;
static std::vector<std::filesystem::path> gUserTracks;
static size_t gUserTrack = 0;
static bool gUserTrackStarted = false;
static bool gRadioStarted = false;
static bool gRadioRestarted = false;
static void refreshVcsUserTracks() {
    const auto directory = UserFilesDirectory(true);
    if (!directory.empty()) {
        std::error_code error;
        std::filesystem::create_directories(directory / L"User Tracks", error);
    }
    gUserTracks = FindUserTracks(directory);
    const auto previousTracks = FindUserTracks(OldUserFilesDirectory(true));
    gUserTracks.insert(gUserTracks.end(), previousTracks.begin(), previousTracks.end());
    gUserTrack = 0;
}
static float gRadioRemaining=0.0f;
static bool gRadioWasDriving=false;
static bool gScriptRadio=false;
static uint32_t gScriptRadioClear=0;
static int gRadioVehicle=-1;
static int gRadioOccupiedVehicle=-1;
static bool gRadioHeld=false;
static std::string gRadioStatus;
static std::array<std::wstring,PlayTestSoundCount> gSoundPaths;
static std::array<int,PlayTestSoundCount> gSoundClips{};
static std::array<CMediaFile,12> gSfxVoices;
static CGameAudio gGameAudio;
static std::array<std::shared_ptr<CGameAudioTicket>,12> gSoundTickets;
static std::array<std::optional<CSoundEvent>,12> gSeveredVoiceEvents;
struct CWeaponLoopVoice {
    CWeaponLoopAudioState state;
    std::shared_ptr<CGameAudioTicket> ticket;
};
static std::array<CWeaponLoopVoice,4> gWeaponLoops;
static std::array<bool,12> gSoundTicketFrontend{};
struct CContinuousVoice {
    uint16_t id=0;
    std::shared_ptr<CGameAudioTicket> ticket;
};
static std::map<int32_t,CContinuousVoice> gContinuousVoices;
static CResprayMotors gResprayMotors;
static std::array<std::shared_ptr<CGameAudioTicket>,8> gMissionTickets;
static std::shared_ptr<CGameAudioTicket> gNativeCutsceneAudio;
static uint32_t gNativeCutsceneAudioLoad=0,gNativeCutsceneAudioClear=0,
    gNativeCutsceneAudioStart=0;
static double gCutsceneMillisecondRemainder=0.0;
static CWindowsCutsceneClock gCutsceneAudioClock;
static std::array<uint64_t,8> gMissionAudioSerials{};
static std::array<int,12> gSfxPriorities{};
static std::vector<size_t> gBankSampleCounts,gBankStrides;
static std::map<std::string,std::wstring> gNamedSounds;
static CNativeAudioCatalog gNativeAudio;
static std::array<std::shared_ptr<CGameAudioTicket>,3> gWaterCannonTickets;
struct CPoliceHeliAudioVoice {
    std::shared_ptr<CGameAudioTicket> ticket;
    std::wstring bankPath;
    size_t sampleSlot=0;
    int32_t vehicleHandle=-1;
};
static std::map<int32_t,CPoliceHeliAudioVoice> gPoliceHeliVoices;
struct CAmbientVoice {
    std::wstring path;
    std::unique_ptr<CMediaFile> player = std::make_unique<CMediaFile>();
    std::shared_ptr<CRadioLoad> load;
    float gain = 0;
    bool attempted = false;
};
static std::array<CAmbientVoice, 2> gAmbience;
static std::shared_ptr<CGameAudioTicket> gRainAmbience;
static CAmbientVoice gScriptMusicVoice;
static int gScriptMusicStream=-1;
static std::shared_ptr<CGameAudioTicket> gMissionPassedTune;
static int32_t gMissionTuneStream=-1;
static uint32_t gMissionTuneSerial=UINT32_MAX;
static float gWaterMix = 0, gAmbientProbe = 0, gExteriorMix = 1;
static CUnderwaterFrame gUnderwaterFrame;
struct CEngineVoice {
    int vehicle = -1;
    int32_t scriptHandle = -1;
    size_t model = SIZE_MAX;
    std::array<std::shared_ptr<CGameAudioTicket>, 8> players;
    bool playerVehicle=false;
    unsigned accelerationGear=UINT32_MAX;
    float gain=0,rev=0,retryAt=0;
    CVcsBoboAudioState bobo;
};
static std::array<CEngineVoice, 4> gEngines;
static uint32_t gAudioVariation=0;
static CVcsAudioRandom gVcsAudioRandom;
static std::wstring gSpeechBank;
static std::vector<CCharacterSpeechState> gSpeechStates;
static std::vector<std::shared_ptr<CGameAudioTicket>> gSpeechTickets;
static std::vector<uint64_t> gSpeechIdentities;
static std::map<int32_t,CCharacterSpeechState> gMissionSpeechStates;
static std::map<int32_t,std::shared_ptr<CGameAudioTicket>> gMissionSpeechTickets;
static std::map<int32_t,uint64_t> gMissionSpeechIdentities;
static CCharacterSpeechGlobal gCharacterSpeechGlobal;
static CCharacterSpeechCamera gCharacterSpeechCamera;
static uint64_t gUnresolvedAudio=0;
static std::vector<std::wstring> gSoundBanks;
static int gSoundBankSelection = 0;
static int gSoundSampleSelection = 0;
static std::string gSoundStatus;
static constexpr const char* gSoundNames[]={"Footstep","Jump","Land","Vehicle enter","Vehicle exit","Damage","Water splash","Weapon fire","Reload","Weapon pickup","Melee","Explosion","Vehicle impact","Vehicle starter","Radio switch","Vehicle alarm","Vehicle door open","Vehicle door close","Melee swing","Tyre pop","Tyre bump","Dismemberment scream","Infected voice","Grapple scream","Stop grapple scream","Grapple death groan","Penance flame","Penance voice"};
static_assert(std::size(gSoundNames) == PlayTestSoundCount);
static bool gPreviewPaintActive = false;
static constexpr UINT kVcsViewportFrameMessage = WM_APP + 45;
static constexpr UINT kToggleWindowMode = WM_APP + 46;
static constexpr DWORD FullScreenStyle = WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
static bool gFullScreenWindow = true;

static HANDLE gViewportFrameTimer = nullptr;
static bool gViewportFrameClockActive = false;
static bool gViewportFrameTickActive = false;
static bool gViewportTimerResolutionChanged = false;
static double gViewportLastFrameTime = 0;
static double gViewportPumpLastTime = 0;
static double gViewportNextFrameTime = 0;
static double gViewportObservedFrameTime = 0;
static bool gViewportSwapSynchronized = false;
static bool gViewportSwapConfigurationDirty = true;

static double FrameTimeSeconds() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void setVcsAeroEnabled(bool enabled);

static void syncVcsConsoleLighting() {
    const int profile=gDebugMenu.Profile();
    gNeoEnabled=profile==4;
    if(gAeroEnabled!=(profile==6)) {
        gAeroQuality=2;
        setVcsAeroEnabled(profile==6);
    }
    gStoriesConsoleProfile=gNeoEnabled||gAeroEnabled?-1:(profile==3?3:2);
    gStoriesSky.setPspLighting(gStoriesConsoleProfile==3);
    gStoriesSky.setPs2Lighting(gStoriesConsoleProfile==2);
    if(gPs2EnvironmentProfile!=gStoriesConsoleProfile)gPs2EnvironmentReady=false;
}

static void updateVcsSkyFrame(double now) {
    syncVcsConsoleLighting();
    const auto* environment=gActive?gRuntime.missionEnvironment:nullptr;
    const double elapsed = gStoriesSkyLastTick > 0 ? now - gStoriesSkyLastTick : 0;
    gStoriesSkyLastTick = now;
    if(environment&&gDtzArchive.gameVariant()==eDtzGameVariant::Vcs) {
        const auto& weather=environment->weatherState;
        gStoriesSky.setNativeWeatherState(unsigned(weather.previous),unsigned(weather.current),
            weather.interpolation,weather.rain);
    }
    const auto rainbowGame=environment?VcsRainbow::Game::Vcs:VcsRainbow::Game::None;
    gStoriesSky.updateRainbow(rainbowGame,gRuntime.extendedAndSaFeatures,
        environment?environment->gameMilliseconds:0u,GetTickCount());
    gStoriesSky.update(float(std::clamp(elapsed, 0.0, 0.25)),
        environment?environment->nativeScriptTimeStep:-1.0f,environment?environment->nativeFrameCounter:0);
    gStoriesSky.setMoonSize(gActive?gRuntime.moonSize:VcsMoon::defaultSize);
    if(gActive)gRuntime.moonAimDirection=gStoriesSky.moonAimDirection();
    if(gDtzArchive.isPsp()) {
        const uint32_t milliseconds=environment?environment->gameMilliseconds:
            uint32_t(std::fmod(std::max(0.0,now)*1000.0,4294967296.0));
        gDtzArchive.nativeWorld().pspWaterSurface.update(milliseconds,
            gStoriesSky.state().windStrength,environment?environment->vcsSwimmingBoundary.waveStrength:0);
    }
}

static void stopVcsFrameClock();
static CModelFile gPlayerModel;
enum class ePlayerAppearance { Stock, Tommy, Cj };
static ePlayerAppearance gPlayerAppearance=ePlayerAppearance::Stock;
static std::optional<CGameModel> gReplacementPlayerStock;
static std::optional<CGameModel> gReplacementCutscenePlayerAsset;
static int32_t gTommyMilitaryGroup=-1;
static std::map<uint8_t,CModelFile> gNativeMarkerModels;
static std::vector<RgbaImage> gPlayerImages;
static std::vector<RgbaImage> gCharredVehicleImages;
static std::vector<std::string> gPlayerTextureNames;
static CScriptFile gGameScm;
static CRunningScript gMissionVm;
static CTheScripts gMissionProgram;
static CCutsceneMgr gNativeCutscene;
static std::map<int32_t,CGameModel> gMissionCharacterAssets;
static std::unique_ptr<CGameModel> gEscalatorStepAsset;
static std::string gEscalatorAssetStatus;
static std::map<std::pair<int32_t,size_t>,CGameModel> gObjectAtomicAssets;
static std::map<int32_t,std::string> gLoadedSpecialModels;
static std::map<int32_t,CAnimationBlendState> gMissionCharacterBlends;
static CScriptWorld gMissionEnvironment;
static bool gBuildingSwapsApplied=false;
static bool gNativeSceneryNeedsRefresh=false;
static std::wstring widen(const std::string& text);

static void synchronizeVcsNativeScenery() {
    const auto synchronize = [&](CArchiveBrowser& browser) {
        browser.synchronizeNativeSceneryTransforms(gDtzArchive.nativeWorld());
    };
    synchronize(gArchiveBrowser);
    for (auto& area : gAreaArchives) if (area.browser) synchronize(*area.browser);
}

static bool refreshVcsNativeScenery(std::string& error) {
    auto scenery=std::make_unique<CArchiveBrowser>();
    CNativeSceneryReport report;
    if(!scenery->loadNativeScenery(gDtzArchive,report,error)) {
        error="Vegetation and objects: "+error;
        return false;
    }
    if(!ApplyNativeObjectVisibility(*scenery,gDtzArchive,
        gMissionEnvironment.invisibleNativeObjects,error))return false;
    CArchiveBrowser* existing=gArchiveBrowser.hasNativeScenery()?&gArchiveBrowser:nullptr;
    for(auto& area:gAreaArchives)if(area.browser&&area.browser->hasNativeScenery()) {
        existing=area.browser.get();
        area.loadError.clear();
        break;
    }
    if(existing)*existing=std::move(*scenery);
    else {
        auto area=std::find_if(gAreaArchives.begin(),gAreaArchives.end(),
            [](const auto& item) {return item.name==L"Vegetation and objects";});
        if(area==gAreaArchives.end()) {
            CAreaArchive added;
            added.name=L"Vegetation and objects";
            added.browser=std::move(scenery);
            gAreaArchives.push_back(std::move(added));
        } else {
            area->browser=std::move(scenery);
            area->loadError.clear();
        }
    }
    gNativeSceneryReport=std::move(report);
    gNativeSceneryNeedsRefresh=false;
    gNativeSceneryStatus=widen(gNativeSceneryReport.summary());
    ++gDtzWorldTextureGeneration;
    const auto log=UserFilesDirectory(
        gDtzArchive.gameVariant()==eDtzGameVariant::Vcs)/L"reVCS-Scenery.log";
    if(!SaveSceneryReport(gNativeSceneryReport,gDtzArchive.companionImgPath(),log))
        gNativeSceneryStatus+=L"; could not write reVCS-Scenery.log";
    error.clear();
    return true;
}

static bool resetVcsBuildingSwaps() {
    gDtzArchive.bindScriptCollisionWorld(nullptr);
    const bool modelsChanged=ResetChangesNativeScenery(gDtzArchive);
    gDtzArchive.resetBuildingSwaps();
    DisableEscalators(gRuntime.escalators,gDtzArchive.nativeWorld());
    gArchiveBrowser.resetBuildingSwaps();
    for(auto& area:gAreaArchives)if(area.browser)area.browser->resetBuildingSwaps();
    gMissionEnvironment.buildingModelSwaps.clear();
    gMissionEnvironment.buildingModelSwapsChanged=false;
    gMissionEnvironment.buildingSwapCommands.clear();
    gMissionEnvironment.invisibleNativeObjects.clear();
    gMissionEnvironment.nativeObjectVisibilityChanged=false;
    gNativeSceneryNeedsRefresh=gNativeSceneryNeedsRefresh||modelsChanged;
    gBuildingSwapsApplied=gNativeSceneryNeedsRefresh;
    if(gNativeSceneryNeedsRefresh) {
        std::string error;
        if(!refreshVcsNativeScenery(error)) {
            gMissionVm.state=eMissionState::Unsupported;
            gMissionVm.diagnostic=error;
            gNativeSceneryStatus=widen(error);
            return false;
        }
    }
    gBuildingSwapsApplied=false;
    synchronizeVcsNativeScenery();
    return true;
}

static bool LoadGameScene(const std::array<float,3>& point,std::string& error);

static bool applyVcsBuildingModelSwap(uint64_t worldKey,
    const CScriptWorld::BuildingModelSwap& swap,bool& changed,std::string& error) {
    changed=false;
    const auto& instances=gDtzArchive.nativeWorld().instances;
    const auto instance=std::find_if(instances.begin(),instances.end(),[&](const auto& item) {
        return ((uint64_t(item.poolHeader)<<32)|item.poolIndex)==worldKey;
    });
    if(instance!=instances.end()&&instance->modelId==swap.replacementModel)return true;
    if(!gDtzArchive.replaceBuildingModel(worldKey,swap.replacementModel)) {
        error="The building to replace is no longer loaded.";return false;
    }
    changed=true;
    gNativeSceneryNeedsRefresh=true;
    gBuildingSwapsApplied=true;
    return true;
}

static bool applyVcsBuildingSwaps() {
    auto& world=gMissionEnvironment;
    const auto failure=[](const std::string& error) {
        gMissionVm.state=eMissionState::Unsupported;
        gMissionVm.diagnostic=error;
        return false;
    };
    if(world.buildingModelSwapsChanged) {
        for(const auto& entry:world.buildingModelSwaps) {
            std::string error;
            bool changed=false;
            if(!applyVcsBuildingModelSwap(entry.first,entry.second,changed,error))return failure(error);
        }
        world.buildingModelSwapsChanged=false;
    }
    auto& commands=gMissionEnvironment.buildingSwapCommands;
    std::set<uint32_t> changedModelIds;
    if(!commands.empty())gBuildingSwapsApplied=true;
    for(const auto& command:commands) {
        const auto apply=[&](CArchiveBrowser& browser) {
            if(command.group)browser.setBuildingSwapGroup(command.key,command.state);
            else {
                browser.setBuildingSwap(command.key,command.state);
                gDtzArchive.applyBuildingSwaps(browser.buildingSwaps(),
                    {{command.key,int32_t(command.state)}},&changedModelIds);
            }
        };
        apply(gArchiveBrowser);
        for(auto& area:gAreaArchives)if(area.browser)apply(*area.browser);
    }
    commands.clear();
    if(CArchiveBrowser::nativeSceneryUsesAnyModel(gDtzArchive,changedModelIds))
        gNativeSceneryNeedsRefresh=true;
    if(!changedModelIds.empty()&&!world.invisibleNativeObjects.empty())
        world.nativeObjectVisibilityChanged=true;
    const bool refresh=gNativeSceneryNeedsRefresh;
    if(refresh) {
        std::string error;
        if(!refreshVcsNativeScenery(error))return failure(error);
        world.nativeObjectVisibilityChanged=true;
    }
    if(refresh||world.nativeObjectVisibilityChanged) {
        gBuildingSwapsApplied=true;
        const CArchiveBrowser* scenery=gArchiveBrowser.hasNativeScenery()?&gArchiveBrowser:nullptr;
        for(const auto& area:gAreaArchives)if(!scenery&&area.browser&&area.browser->hasNativeScenery())scenery=area.browser.get();
        const auto applyVisibility=[&](CArchiveBrowser& browser) {
            std::string error;
            if(!ApplyNativeObjectVisibility(browser,gDtzArchive,world.invisibleNativeObjects,error,scenery))
                return failure(error);
            return true;
        };
        if(!applyVisibility(gArchiveBrowser))return false;
        for(auto& area:gAreaArchives)if(area.browser&&!applyVisibility(*area.browser))return false;
        world.nativeObjectVisibilityChanged=false;
    }
    return true;
}

static uint64_t gPlayerScriptAnimationSerial=0;
static float gPlayerScriptAnimationStart=0;
static CMocapArchive gMocap;
static CAnimFile gScmMocapAnimation;
static bool gScmMocapLoaded=false;
static CGxtFile gMissionGxt;
static CMediaFile gCutsceneVideo;
static CMediaFile gCutsceneAudio;
#include "src/frontend/OpeningMovies.h"
static COpeningMovies<CMediaFile> gOpeningMovies;
static COpeningMovieSkipInput gOpeningInput;
static std::wstring gCutscenePending;
static bool gCutsceneActive = false;
static bool gCutsceneSkippingVideo = false;
static std::string gCutsceneStatus;
static uint32_t gScmCutsceneLoadSeen = 0;
static uint32_t gScmCutsceneStartSeen = 0;
static uint32_t gScmCutsceneClearSeen = 0;
static std::wstring gScmCutsceneMovie;
static std::string gScmCutsceneAnimation;
static bool gScmCutsceneAnimationActive = false;
static bool gScmCutsceneVideoActive = false;
static GLuint gCutsceneTexture = 0;
static CRetailAssetIndex gRetailAssets;
static bool gOpeningStarted = false;
static double gLaunchTime = 0;
static int gGraphicsReadyMs = -1, gStingMs = -1, gIntroMs = -1;

static int LaunchMilliseconds() {
    return int((FrameTimeSeconds() - gLaunchTime) * 1000.0);
}

static bool gWaitingForMenu = false;

struct CStartupFiles {
    std::unique_ptr<CDtzArchive> game;
    CRetailAssetIndex assets;
    std::string error;
};
static std::future<CStartupFiles> StartupFiles;

static CStartupFiles ReadStartupFiles(const std::filesystem::path& path) {
    CStartupFiles files;
    files.game = std::make_unique<CDtzArchive>();
    if (!files.game->loadFromFile(path.wstring(), files.error)) {
        if (files.error.empty()) files.error = "Could not open the game archive.";
    } else if (files.game->gameVariant() != eDtzGameVariant::Vcs) {
        files.error = "Select the PSP or PS2 game files for Vice City Stories.";
    } else {
        files.error.clear();
        files.assets = DiscoverRetailAssets(path.wstring(), {}, {});
    }
    return files;
}
static std::string gStatus;
static std::string gGameStartError;
static const char* gGameStartStage=nullptr;
static bool gPlayerLoaded = false;
static bool gTrafficLoaded = false;
static bool gScmLoaded = false;
static std::wstring gScmPath;
static std::string gPlayerName;
static std::string gPedestrianName;
static bool gPedestrianLoaded = false;
static CPedAnimations gPlayerAnimation;
static CAnimFile gExtendedClimbAnimations;
static CSaDivingBank gExtendedDivingAnimations;
static CAnimFile gExtendedCrouchAnimations;
static CPlayerTurnBank gPlayerTurnBank;
static CCivilianAnimations gCivilianAnimations;
static bool gExtendedClimbAnimationsLoaded=false;
static bool gExtendedCrouchAnimationsLoaded=false;
static CPedAnimations gPedestrianAnimation;
static CAnimationBlendState gPlayerBlend;
static std::vector<CAnimationBlendState> gPedestrianBlends;
static std::shared_ptr<const CGameModel> gStandardPlayerCharacter;

static std::filesystem::path HdCharacterDirectory() {
    return std::filesystem::path(executableDirectory())/L"assets"/L"hd_characters";
}


static bool LoadWindowsGameplayModels(const CDtzArchive& archive,
    const std::vector<std::string>& names,std::vector<CGameModel>& assets,std::string& error) {
    return revcsLoadModels(archive,names,assets,error);
}

static std::map<size_t,CAnimationTransition> gVehicleDriverTransitions;
static std::set<uint32_t> gCompiledScriptModels;
static uint64_t gCompiledScriptModelsRevision = UINT64_MAX;
static void synchronizeVcsCompiledScriptModels() {
    SynchronizeCompiledModelRevision(gCompiledScriptModels,
        gMissionEnvironment.residentModels,gCompiledScriptModelsRevision,
        gDtzArchive.contentRevision());
}
static ePedMotion gPlayerMotion = ePedMotion::Idle;
static float gAnimationTime = 0;
static float gPlayerHeading = 0;
static CCamera gCamera;
#include "Empire.h"
static bool gCameraRefocusRequested = false;
static bool gCameraCentreHeld = false;
static CVehicleSirenControls gSirenControls;
static bool gHornHeld=false;
static std::string gAnimationStatus;


enum class ArchivePlacementGizmoAxis { None, X, Y, Z };
struct ArchivePlacementGizmoScreen {
    bool valid = false;
    int centerX = 0;
    int centerY = 0;
    int endX[3] = {};
    int endY[3] = {};
    bool axisValid[3] = {};
    float worldLength = 1.0f;
};

static std::wstring widen(const std::string& text) {
    if (text.empty()) return L"";

    auto convert = [&](UINT codePage, DWORD flags) -> std::wstring {
        const int size = MultiByteToWideChar(codePage, flags, text.data(), int(text.size()), nullptr, 0);
        if (size <= 0) return {};
        std::wstring result(size_t(size), L'\0');
        if (MultiByteToWideChar(codePage, flags, text.data(), int(text.size()), result.data(), size) != size) return {};
        return result;
    };

    std::wstring result = convert(CP_UTF8, MB_ERR_INVALID_CHARS);
    if (result.empty()) result = convert(1252, 0);
    if (result.empty()) {
        result.reserve(text.size());
        for (unsigned char ch : text) result.push_back(ch >= 0x20 && ch < 0x7f ? wchar_t(ch) : L'?');
    }

    for (wchar_t& ch : result) {
        if (ch < 0x20 && ch != L'\t') ch = L' ';
        if (ch >= 0xD800 && ch <= 0xDFFF) ch = L'?';
    }
    return result;
}

static std::string narrow(const std::wstring& text) {
    if (text.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return "";
    std::string result(size_t(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, result.data(), size, nullptr, nullptr) <= 0) return "";
    result.resize(size_t(size - 1));
    return result;
}

static COLORREF PaneBorderColor() {
    return RGB(238, 48, 145);
}

static COLORREF BlendUiColor(COLORREF base, COLORREF accent, int accentPercent) {
    accentPercent = std::clamp(accentPercent, 0, 100);
    const int basePercent = 100 - accentPercent;
    return RGB(
        (GetRValue(base) * basePercent + GetRValue(accent) * accentPercent) / 100,
        (GetGValue(base) * basePercent + GetGValue(accent) * accentPercent) / 100,
        (GetBValue(base) * basePercent + GetBValue(accent) * accentPercent) / 100);
}

static void ApplyWindowColour() {
    if (!gMainWindow) return;
    const DWORD pink = PaneBorderColor();
    const DWORD white = RGB(255, 250, 253);
    DwmSetWindowAttribute(gMainWindow, DWMWA_CAPTION_COLOR, &pink, sizeof(pink));
    DwmSetWindowAttribute(gMainWindow, DWMWA_BORDER_COLOR, &pink, sizeof(pink));
    DwmSetWindowAttribute(gMainWindow, DWMWA_TEXT_COLOR, &white, sizeof(white));
}

static constexpr size_t REVCS_MAX_RECENT_FILES = 8;

static std::string UiTextUtf8(const wchar_t* english);
static std::string UiWindowTitle(const wchar_t* english, const char* stableId);

static void layoutChildren(HWND hwnd);
static bool GameControlsAvailable();
static std::string WindowsMissingWorldFiles();

static bool startVcsPlayTest();

static std::future<CRetailHudAssets> MenuArtwork;
static void FinishLoadingMenu();
static const CArchiveBrowser* loadedDtzAreaBrowser(size_t index);

static void drawVcsNativeWorldOverlays();
static void refreshModeUi();

static bool sameWideNoCase(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (towlower(a[i]) != towlower(b[i])) return false;
    }
    return true;
}

static std::string asciiLower(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return result;
}

static void setStatus(const std::wstring& text) {
    gStatusText = text;
    OutputDebugStringW((text + L"\n").c_str());
}

static std::wstring openFileDialog(const wchar_t* filter) {
    wchar_t fileName[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = gMainWindow;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return L"";
    return fileName;
}

#include "SaveDialog.h"
#include "TextureNames.h"
#include "RenderMode.h"
#include "src/platform/windows/render/Shaders.h"
static bool gDearImGuiReady = false;
static CManual gManual;

static float GameMusicFadeGain() {
    const auto& world=gMissionEnvironment;
    return world.musicDoesFade?1.0f-std::clamp(world.fadeAlpha,0.0f,1.0f):1.0f;
}
static void stopVcsMissionPassedTune(bool restoreMusic=false) {
    if(gMissionPassedTune)gMissionPassedTune->cancelled=true;
    gMissionPassedTune.reset();gMissionTuneStream=-1;
}

static bool playVcsMissionPassedTune(int32_t stream,bool looping,std::string& error) {
    const char* stem=VcsMusicStreamStem(stream,gDtzArchive.isPsp());
    if(!stem) {error="The game has no mission-complete music entry for this number.";return false;}
    std::wstring selected;bool nativeStream=false;
    for(const auto& asset:gRetailAssets.files) {
        if(asset.group!="Audio"||!asset.bytes)continue;
        const auto path=std::filesystem::path(asset.path);
        auto name=path.stem().string(),extension=path.extension().string();
        const auto lower=[](unsigned char value){return char(std::tolower(value));};
        std::transform(name.begin(),name.end(),name.begin(),lower);
        std::transform(extension.begin(),extension.end(),extension.begin(),lower);
        if(name!=stem)continue;
        if(extension!=".vb"&&extension!=".at3"&&extension!=".aa3"&&extension!=".oma"&&extension!=".wav"&&
            extension!=".mp3"&&extension!=".ogg"&&extension!=".flac")continue;
        if(selected.empty()||(!nativeStream&&extension==".vb")) {selected=asset.path;nativeStream=extension==".vb";}
    }
    if(selected.empty()) {error="Mission-complete music file is missing: "+std::string(stem);return false;}
    auto ticket=gGameAudio.submit(selected,0,false,gRuntime.sounds?GameMusicFadeGain():0,true,looping,false,
        std::string(stem)=="miscom2"?eFrontendAmbience::MissionPassed:eFrontendAmbience::None);
    if(ticket->failed) {error="Mission completion music: "+ticket->diagnostic;return false;}
    stopVcsMissionPassedTune();
    gMissionPassedTune=std::move(ticket);gMissionTuneStream=stream;
    gMissionTuneSerial=gMissionEnvironment.missionPassedTuneSerial+1;
    error.clear();return true;
}
static void updateVcsMissionPassedTune() {
    auto& world=gMissionEnvironment;
    if(!gActive||world.missionPassedTune<0) {stopVcsMissionPassedTune();return;}
    if(!gMissionPassedTune&&gMissionTuneSerial!=world.missionPassedTuneSerial) {
        std::string error;
        if(!playVcsMissionPassedTune(world.missionPassedTune,world.missionTuneLoop,error))gSoundStatus=error;
        gMissionTuneSerial=world.missionPassedTuneSerial;
    }
    if(!gMissionPassedTune)return;
    auto& ticket=*gMissionPassedTune;
    ticket.paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
    ticket.gain=gRuntime.sounds&&world.frontendAudioEnabled?gMusicVolume*GameMusicFadeGain():0;
    if(ticket.failed)gSoundStatus="Mission completion music: "+ticket.diagnostic;
    if(ticket.finished) {stopVcsMissionPassedTune();world.missionPassedTune=-1;world.missionTuneLoop=false;}
}
static void refreshVcsClearedActorPresentation(size_t previousCars,size_t previousPedestrians) {
    if(gNativeVehicles.size()<previousCars) {
        const int32_t occupied=gRuntime.occupiedVehicle;
        if(gRadioOccupiedVehicle>=0)gRadioOccupiedVehicle=occupied;
        if(occupied>=0&&size_t(occupied)<gNativeVehicles.size()&&
            size_t(occupied)<gRuntime.vehicles.size())gRadioVehicle=occupied;
        else {
            gRadioVehicle=-1;
            gRadioWasDriving=false;
        }
        for(auto& voice:gEngines) {
            for(auto& player:voice.players) {
                if(player)player->cancelled=true;
                player.reset();
            }
            voice.vehicle=-1;
        }
    }
    if(gNativePedestrians.size()<previousPedestrians) {
        gPedestrianBlends.assign(gNativePedestrians.size(),{});
        gPedShotSeen.resize(gNativePedestrians.size());
        for(size_t index=0;index<gNativePedestrians.size()&&index<gRuntime.pedestrians.size();++index)
            gPedShotSeen[index]=gRuntime.pedestrians[index].shotSerial;
    }
}

#include "src/platform/windows/game/Audio.h"
#include "src/platform/windows/game/Loading.h"
#include "Controls.h"
static bool ensureVcsPlayTestVehicleModel(uint32_t modelId);
#include "src/save/GenericGameStorage.h"

static bool ensureVcsCompiledScriptModel(uint32_t model,std::string& error);

static CGallery gGallery;
static bool gGalleryCaptureRequested=false;
static void OpenGallery() {
    gGallery.open(UserFilesDirectory(gMissionVm.vcs));
}

static void CaptureGalleryPhoto(HDC dc) {
    static uint32_t lastPhoto=0;
    if(!gActive) {lastPhoto=0;gGalleryCaptureRequested=false;return;}
    const uint32_t serial=gRuntime.photographSerial;
    if(serial==lastPhoto&&!gGalleryCaptureRequested) return;
    lastPhoto=serial;
    const bool requested=gGalleryCaptureRequested;
    gGalleryCaptureRequested=false;
    if(serial==0&&!requested)return;
    gGallery.setDirectory(UserFilesDirectory(gMissionVm.vcs));
    std::string error;
    const auto path=gGallery.nextPath(error);
    if(path.empty()){gStatus="Gallery: "+error;return;}
    RgbaImage image;
#ifdef REVCS_ENABLE_DIRECTX
    if(VcsDx::active()) {
        if(!VcsDx::captureFrame(image.rgba,image.width,image.height,error)) {
            std::error_code ignored;std::filesystem::remove(path,ignored);
            gStatus="Gallery: "+error;return;
        }
    } else
#endif
    {
        RECT bounds{};
        const HWND viewport=WindowFromDC(dc);
        if(!viewport||!GetClientRect(viewport,&bounds)||bounds.right<=0||bounds.bottom<=0||
            uint64_t(bounds.right)*uint64_t(bounds.bottom)>67108864) {
            std::error_code ignored;std::filesystem::remove(path,ignored);
            gStatus="Gallery: invalid framebuffer size.";return;
        }
        image.width=int(bounds.right);image.height=int(bounds.bottom);
        image.rgba.resize(size_t(image.width)*size_t(image.height)*4);
        GLint alignment=4;glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);
        glPixelStorei(GL_PACK_ALIGNMENT,1);glReadBuffer(GL_BACK);
        glReadPixels(0,0,image.width,image.height,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        glPixelStorei(GL_PACK_ALIGNMENT,alignment);
        const size_t rowBytes=size_t(image.width)*4;
        for(int row=0;row<image.height/2;++row)
            for(size_t column=0;column<rowBytes;++column)
                std::swap(image.rgba[size_t(row)*rowBytes+column],
                    image.rgba[size_t(image.height-row-1)*rowBytes+column]);
    }
    if(!savePngWithWic(path.wstring(),image,error)) {
        std::error_code ignored;std::filesystem::remove(path,ignored);
        gStatus="Gallery: "+error;
    }
}

static void DrawGallery() {
    gGallery.draw([](const std::filesystem::path& path,int& width,int& height,
        std::vector<uint8_t>& pixels,std::string& error) {
        RgbaImage image;
        if(!loadImageWithWic(path.wstring(),image,error))return false;
        width=image.width;height=image.height;pixels=std::move(image.rgba);return true;
    });
}

#include "src/frontend/Frontend.h"

static void OpenPauseMenu() {
    gVehicleKeyPressed=false;
    gVehicleButton.suspend();
    SuspendWeaponKeys();
    gRuntime.vehicleEntryInput={};
    CCameraInput unused{};
    ReadPcAimMouse(gPreview,false,unused);
    gRuntime.pauseMenu=true;
    gRuntime.pauseOptions=false;
    gRuntime.pauseMap=false;
    gWaitForInputRelease=true;
    gMenuInputEnabledAt=GetTickCount64();
    ResetFrontendKeyboard();
    gPlayerCameraLastTick=0;
    if(gPreview)SetFocus(gPreview);
}

static void ResumeFromPauseMenu() {
    gRuntime.pauseMenu=false;
    gRuntime.paused=false;
    gRuntime.pauseOptions=false;
    gRuntime.pauseMap=false;
    gGameMenu.close();
    gRetailFrontendWasOpen=false;
    ResetFrontendKeyboard();
    gWaitForInputRelease=false;
    gMenuInputEnabledAt=0;
    gPlayerCameraLastTick=0;
    gNativeTrafficLastTick=FrameTimeSeconds();
    if(gDearImGuiReady&&ImGui::GetCurrentContext())ImGui::SetWindowFocus(nullptr);
    if(gPreview)SetFocus(gPreview);
}

static CRetailHudAssets ReadMenuArtwork() {
    CRetailHudAssets hud;
    std::vector<std::wstring> frontendTextures;
    for(const auto& asset:gRetailAssets.files) {
        if(asset.group!="World")continue;
        const auto path=std::filesystem::path(asset.path);
        auto stem=path.stem().string();
        std::transform(stem.begin(),stem.end(),stem.begin(),
            [](unsigned char c){return char(std::tolower(c));});
        if(!HudDictionaryWanted(stem)&&stem.find("loadsc")!=0&&
            stem.find("splash")!=0&&stem!="emphud")continue;
        auto ext=path.extension().wstring();
        std::transform(ext.begin(),ext.end(),ext.begin(),
            [](wchar_t c){return wchar_t(std::towlower(c));});
        if(ext==L".chk"||ext==L".xtx"||ext==L".txd")
            frontendTextures.push_back(asset.path);
    }
    hud.load(gDtzArchive,frontendTextures);
    return hud;
}

static void FinishLoadingMenu() {
    if(gFrontendAssetsReady)return;
    if(MenuArtwork.valid())gHudAssets=MenuArtwork.get();
    CAudioMixer::selectAudioMode(gDtzArchive.isPsp()?eAudioMode::Psp:eAudioMode::Ps2);
    LoadGameLanguage();
    discoverVcsPlayTestSounds();
    if (gDtzArchive.isPsp()) {
        discoverVcsPlayTestRadio();
        RetailFrontendPreferences(false);
    }
    gRetailFrontend.pages.clear();
    if(!gRetailFrontend.loadFromGamePaths({
        std::filesystem::path(gDtzArchive.sourcePath()),
        std::filesystem::path(gArchiveBrowser.lvzPath())})) {
        gStatus=gRetailFrontend.error;
        return;
    }
    gFrontendAssetsReady=true;
    gStatus="Main menu ready.";
}

static bool sampleVcsMobilePhone(int32_t handle,CPedAnimations& animation,
    const CModelFile& model,std::vector<CModelPoint>& points,std::string& error) {
    auto& phones=gMissionEnvironment.mobilePhones;
    const int32_t player=0;
    if(handle==player&&gRuntime.health<=0) {phones.erase(handle);return false;}
    const auto found=phones.find(handle);
    if(found==phones.end())return false;
    float elapsed=float(gMissionEnvironment.gameMilliseconds-found->second.startedAt)/1000;
    std::string clip=found->second.answering?"PHONE_in":"PHONE_out";
    float duration=animation.namedClipDuration(clip);
    if(elapsed>=duration) {
        if(!found->second.answering) {phones.erase(found);return false;}
        elapsed-=duration;clip="PHONE_talk";duration=animation.namedClipDuration(clip);
        if(duration>0)elapsed=std::fmod(elapsed,duration);
    }
    return animation.hasNamedClip(clip)&&animation.sampleNamedClip(model,clip,elapsed,points,error);
}


static bool MissionModelAssetName(int32_t model, std::string& name) {
    const auto alias = gMissionEnvironment.specialModelNames.find(model);
    if (alias != gMissionEnvironment.specialModelNames.end()) {
        name = alias->second;
        return true;
    }
    size_t index = 0;
    return model >= 0 && gDtzArchive.findModelDirEntryByModelId(uint32_t(model), index, name);
}

static void invalidateVcsMissionModel(int32_t model) {
    InvalidateMissionModelResources(model,gMissionCharacterAssets,
        gCompiledScriptModels);
    for (auto iterator = gObjectAtomicAssets.begin(); iterator != gObjectAtomicAssets.end();) {
        if (iterator->first.first == model) {
            iterator = gObjectAtomicAssets.erase(iterator);
        } else {
            ++iterator;
        }
    }
    gMissionEnvironment.residentModels.erase(model);
    ++gGraphicsRevision;
}

static bool NativeModelSphere(int32_t model,CVector& center,float& radius) {
    const auto& bytes=gDtzArchive.unpackedBytes();
    const auto word=[&](size_t offset) {
        uint32_t value=0;
        if(offset<=bytes.size()&&bytes.size()-offset>=4)std::memcpy(&value,bytes.data()+offset,4);
        return value;
    };
    if(model<0||uint32_t(model)>=word(0x38))return false;
    const uint32_t table=word(0x3C),info=word(size_t(table)+size_t(model)*4);
    const uint32_t collision=info?word(size_t(info)+0x14):0;
    if(collision&&uint64_t(collision)+16<=bytes.size()) {
        std::memcpy(&center.x,bytes.data()+collision,4);
        std::memcpy(&center.y,bytes.data()+collision+4,4);
        std::memcpy(&center.z,bytes.data()+collision+8,4);
        std::memcpy(&radius,bytes.data()+collision+12,4);
        return std::isfinite(center.x)&&std::isfinite(center.y)&&std::isfinite(center.z)&&
            std::isfinite(radius)&&radius>=0&&radius<100000;
    }
    const auto found=gDtzArchive.nativeWorld().collisionModels.find(uint32_t(model));
    if(found==gDtzArchive.nativeWorld().collisionModels.end())return false;
    center=found->second.boundingCenter;radius=found->second.boundingRadius;
    return true;
}

static bool sampleVcsCrouch(int32_t handle,CPedAnimations& animation,
    const CModelFile& model,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    return SampleCrouchPose(gMissionEnvironment,
        gRuntime,handle,animation,model,blend,points,error,skinGeometry);
}

static void prepareVcsMissionWeaponPose(int32_t handle,const CGameModel& asset,
    CAnimationBlendState& blend) {
    const auto found=gMissionEnvironment.missionCharacters.find(handle);
    const auto state=gRuntime.missionCombat.find(handle);
    if(found==gMissionEnvironment.missionCharacters.end()||state==gRuntime.missionCombat.end())return;
    const auto& character=found->second;const auto& combat=state->second;
    if(combat.weapon>=gRuntime.weapons.size()||character.animationId>=0)return;
    const auto& weapon=gRuntime.weapons[combat.weapon];
    blend.presentationTime=gAnimationTime;
    const bool aiming=MissionPoseTarget(blend,asset.model,gRuntime,
        gMissionEnvironment,handle,character,combat,1.8f);
    blend.pspPoliceCombatPose=gDtzArchive.isPsp()&&
        (character.type==6||character.pedStats.name=="STAT_COP")&&
        (aiming||combat.melee.active||blend.weaponAimBlend>0);
    if(blend.weaponIndex!=combat.weapon) {
        blend.weaponIndex=combat.weapon;blend.upperActive=false;blend.weaponReloading=false;
        blend.weaponAimBlend=0;blend.weaponAimTime=0;blend.weaponAimWasActive=false;
        blend.weaponAimIk={};
    }
    const bool nativeRanged=combat.ranged.active&&combat.ranged.weapon==combat.weapon;
    const bool reloading=nativeRanged?combat.ranged.reloading:combat.reloading>0;
    if(reloading!=blend.weaponReloading)blend.upperStartedAt=gAnimationTime;
    const float shotAge=float(gMissionEnvironment.gameMilliseconds-character.shotAt)*.001f;
    const bool firing=weapon.fireType==0?combat.melee.active:combat.standingGunAnimation?nativeRanged:
        character.hasShot&&shotAge<std::max(.5f,weapon.interval);
    if(firing&&!reloading)blend.upperStartedAt=gAnimationTime-(weapon.fireType==0?combat.melee.elapsed:shotAge);
    blend.weaponAiming=aiming&&weapon.fireType!=0;blend.weaponReloading=reloading;
    blend.upperActive=reloading||firing;
    blend.weaponAnimationTime=nativeRanged?combat.ranged.time:
        weapon.fireType==0&&combat.melee.active?combat.melee.elapsed:-1.0f;
    blend.weaponAnimationWeight=nativeRanged?combat.ranged.blend:1.0f;
    gPedestrianAnimation.selectWeaponAction(weapon,reloading?"reload":firing?"fire":"aim",
        weapon.fireType==0?combat.melee.moving:MissionTravelSpeed(character,blend)>0,
        weapon.fireType==0?combat.melee.sequence:combat.shotSerial,gMissionEnvironment.vcsFollowerLocomotionGroup(character,character.animationGroup),
        aiming,character.type==6);
}

static bool sampleVcsScriptAssociation(int32_t handle, CPedAnimations& animation,
    const CModelFile& model, CAnimationBlendState& blend,
    std::vector<CModelPoint>& points, std::string& error, bool skinGeometry=true) {
    const auto& world = gMissionEnvironment;
    const auto found = world.scriptedCharacterAnimations.find(handle);
    if (found == world.scriptedCharacterAnimations.end()) return false;
    const auto& association = found->second;
    return animation.sampleScriptAnimation(model, association.animation, association.group,
        world.characterAnimationTime(handle, 0), association.weight, blend, points, error, skinGeometry);
}

#include "src/platform/windows/game/MissionActors.h"
#include "src/renderer/FrameBlur.h"

static bool presentVcsViewport(HDC dc) {
    CFrameTraceScope<> timing(gFrameStageTraceEnabled,gFrameTraceStages.present);
    const bool overrideSync=gActive&&DebugRender.enabled&&DebugRender.syncChanged;
    const bool noSync=overrideSync?!DebugRender.vsync:UnlimitedFrames();
    if(VcsDx::active()) {
        VcsDx::setUnlimitedPresentation(noSync);
        gViewportSwapSynchronized=false;
        return SwapBuffers(dc)!=FALSE;
    }
    using SetInterval=BOOL (WINAPI*)(int);
    using GetInterval=int (WINAPI*)();
    static HGLRC configuredContext=nullptr;
    static HMONITOR configuredMonitor=nullptr;
    static ePlayFrameMode configuredMode=ePlayFrameMode::Fps60;
    static bool configuredUnlimited=false;
    const HGLRC context=wglGetCurrentContext();
    const HMONITOR monitor=MonitorFromWindow(gMainWindow,MONITOR_DEFAULTTONEAREST);
    const auto mode=gActive?gPlayFrameMode:ePlayFrameMode::Fps60;
    static bool configuredLimit=false;
    const bool customLimit=DebugFrameLimit();
    if(gViewportSwapConfigurationDirty||context!=configuredContext||customLimit!=configuredLimit||
        monitor!=configuredMonitor||mode!=configuredMode||noSync!=configuredUnlimited) {
        configuredContext=context;
        configuredMonitor=monitor;
        configuredMode=mode;
        configuredUnlimited=noSync;
        configuredLimit=customLimit;
        gViewportSwapConfigurationDirty=false;
        gViewportSwapSynchronized=false;
        const auto setInterval=reinterpret_cast<SetInterval>(getOpenGlProcAddress("wglSwapIntervalEXT"));
        const auto getInterval=reinterpret_cast<GetInterval>(getOpenGlProcAddress("wglGetSwapIntervalEXT"));
        MONITORINFOEXW information{};
        information.cbSize=sizeof(information);
        DEVMODEW display{};
        display.dmSize=sizeof(display);
        const bool haveRefresh=GetMonitorInfoW(monitor,reinterpret_cast<MONITORINFO*>(&information))&&
            EnumDisplaySettingsW(information.szDevice,ENUM_CURRENT_SETTINGS,&display);
        // # Use the game clock for a custom frame limit.
        const int interval=customLimit?0:PresentationSwapInterval(mode,
            haveRefresh?double(display.dmDisplayFrequency):0.0,noSync);
        if(setInterval) {
            const int requested=noSync?0:(interval>0?interval:1);
            const bool accepted=setInterval(requested)!=FALSE;
            gViewportSwapSynchronized=interval>0&&accepted&&(!getInterval||getInterval()==interval);
            if(!accepted&&!noSync)setInterval(1);
        }
    }
    return SwapBuffers(dc)!=FALSE;
}

static CPs2PostEffectsGl gPs2PostEffects;
static CUnderwaterGl gUnderwater;
static bool gUnderwaterRendered=false;
static CVector WorldCameraEye();
static float WorldModelLodMultiplier(const CVector& cameraEye);

static void drawVcsUnderwaterScene() {
    if(VcsDx::directGameplayRendering())return;
    if((DebugRender.enabled&&!DebugRender.water)||!gDisplaySettings.showWater||gUnderwaterRendered||
        !gActive||!gPlayerCameraEnabled||
        gOpenGlRenderMode!=eOpenGlRenderMode::Stories||gOpeningMovies.active()||
        !NeedsUnderwaterComposite(gUnderwaterFrame,VcsDx::direct3D11()))return;
    if(VcsDx::active())VcsDx::drawUnderwater(gUnderwaterFrame);
    else {
        stopStoriesShaderProgram();
        gUnderwater.draw(gUnderwaterFrame,wglGetCurrentContext(),getOpenGlProcAddress);
    }
    gUnderwaterRendered=true;
}

#include "src/renderer/effects/LavaGlowWindows.h"



static void restoreVcsDx11WorldState() {
    if(!VcsDx::direct3D11())return;
    stopStoriesShaderProgram();
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glStencilMask(~0u);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER,0.0f);
    glColor4ub(255u,255u,255u,255u);
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
}

struct CDirectSceneCamera {
    bool active=false;
    GLfloat projection[16]{},view[16]{};
    GLint viewport[4]{};
    CDirectSceneCamera() : active(VcsDx::direct3D11()) {
        if(!active)return;
        glGetFloatv(GL_PROJECTION_MATRIX,projection);
        glGetFloatv(GL_MODELVIEW_MATRIX,view);
        glGetIntegerv(GL_VIEWPORT,viewport);
    }
    void restore() const {
        if(!active)return;
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glMatrixMode(GL_PROJECTION);glLoadMatrixf(projection);
        glMatrixMode(GL_MODELVIEW);glLoadMatrixf(view);
    }
};

#include "src/control/OfficeCrt.h"

struct CGaze {
    struct Center {
        float x=0,y=0,z=0;
        unsigned count=0;
    } eyes[2],mid;
    std::vector<unsigned char> side;

    bool sample(const CModelFile& model,const std::vector<CModelPoint>& pose) {
        const auto& weights=model.previewSkinWeights();
        if(weights.empty()||weights.size()!=pose.size())return false;
        std::vector<unsigned char> joint;
        for(const auto& bone:model.armatureBones()) {
            const auto name=normalizeMaterialTextureName(bone.name);
            joint.push_back(name=="l_eyejnt"||name=="leyejnt"?1:
                            name=="r_eyejnt"||name=="reyejnt"?2:0);
        }
        if(std::find(joint.begin(),joint.end(),1)==joint.end())return false;
        side.resize(weights.size());
        for(size_t i=0;i<weights.size();++i) {
            const auto& skin=weights[i];
            for(uint32_t j=0;j<skin.influenceCount&&j<skin.MaxInfluences;++j) {
                const auto& w=skin.influences[j];
                if(w.boneIndex>=joint.size()||!joint[w.boneIndex]||w.weight<.5f)continue;
                side[i]=joint[w.boneIndex];
                auto& center=eyes[side[i]-1];
                center.x+=pose[i].x;
                center.y+=pose[i].y;
                center.z+=pose[i].z;
                ++center.count;
                break;
            }
        }
        for(auto& center:eyes) {
            if(center.count<3)return false;
            const float scale=1.f/float(center.count);
            center.x*=scale;
            center.y*=scale;
            center.z*=scale;
            mid.x+=.5f*center.x;
            mid.y+=.5f*center.y;
            mid.z+=.5f*center.z;
        }
        return true;
    }

    bool fitSockets(const CModelFile& model,const std::vector<CModelPoint>& pose) {
        const auto& uv=model.previewTexcoords();
        if(uv.size()!=side.size())return false;
        for(int eye=0;eye<2;++eye) {
            Center& center=eyes[eye];
            double rows[4][5]={};
            int count=0;
            for(size_t i=0;i<side.size();++i)if(side[i]==eye+1) {
                if(uv[i].u>.5f||uv[i].v<.5f) {side[i]=0;continue;}
                const auto& p=pose[i];
                const double term[]={100*(p.x-center.x),100*(p.y-center.y),100*(p.z-center.z),1.};
                double square=0;
                for(int j=0;j<3;++j)square+=term[j]*term[j];
                for(int j=0;j<4;++j) {
                    for(int k=0;k<4;++k)rows[j][k]+=term[j]*term[k];
                    rows[j][4]+=term[j]*square*.5;
                }
                ++count;
            }
            if(count<8)return false;
            for(int j=0;j<4;++j) {
                int pivot=j;
                for(int k=j+1;k<4;++k)if(std::abs(rows[k][j])>std::abs(rows[pivot][j]))pivot=k;
                if(std::abs(rows[pivot][j])<1e-7)return false;
                if(pivot!=j)std::swap(rows[j],rows[pivot]);
                const double divisor=rows[j][j];
                for(int k=j;k<5;++k)rows[j][k]/=divisor;
                for(int r=0;r<4;++r)if(r!=j) {
                    const double scale=rows[r][j];
                    for(int k=j;k<5;++k)rows[r][k]-=scale*rows[j][k];
                }
            }
            double radius2=2*rows[3][4];
            for(int j=0;j<3;++j)radius2+=rows[j][4]*rows[j][4];
            if(!(radius2>.49&&radius2<6.25))return false;
            center.x+=float(.01*rows[0][4]);
            center.y+=float(.01*rows[1][4]);
            center.z+=float(.01*rows[2][4]);
        }
        mid.x=(eyes[0].x+eyes[1].x)*.5f;
        mid.y=(eyes[0].y+eyes[1].y)*.5f;
        mid.z=(eyes[0].z+eyes[1].z)*.5f;
        return true;
    }

    void follow(std::vector<CModelPoint>& pose,const std::vector<CGaze>& cast,
                CSceneDetails& state,float time) const {
        const float dx=eyes[0].x-eyes[1].x,dy=eyes[0].y-eyes[1].y;
        const float span=std::hypot(dx,dy);
        if(!(span>.025f&&span<.105f))return;
        const float sx=dx/span,sy=dy/span;
        const float dt=time-state.previousTime;
        if(state.previousTime<0||dt<0||dt>.35f) {
            state.partner=-1;
            state.yaw=state.pitch=0;
        }
        float best=0,desiredYaw=0,desiredPitch=0;
        int partner=-1;
        for(size_t k=0;k<cast.size();++k) {
            const auto& other=cast[k];
            if(other.side.empty())continue;
            const float x=other.mid.x-mid.x,y=other.mid.y-mid.y,z=other.mid.z-mid.z;
            const float range=std::hypot(x,y),forward=sy*x-sx*y;
            if(!(range>.30f&&range<6.f&&forward>.68f*range&&std::abs(z)<range*.65f))continue;
            const float facing=forward/range;
            const float score=(facing-.68f)*(6-range)/(range+.45f)*(state.partner==int(k)?1.3f:1.f);
            if(score<=best)continue;
            best=score;
            partner=int(k);
            const float fade=std::clamp(score*5.f,0.f,1.f);
            desiredYaw=fade*std::clamp(.32f*std::atan2(sx*x+sy*y,forward),-.125f,.125f);
            desiredPitch=fade*std::clamp(.22f*std::atan2(z,range),-.063f,.063f);
        }
        state.partner=partner;
        state.previousTime=time;
        const float blend=1.f-std::exp(-13.f*std::clamp(dt,0.f,.08f));
        state.yaw+=blend*(desiredYaw-state.yaw);
        state.pitch+=blend*(desiredPitch-state.pitch);
        const float yaw=state.yaw,pitch=state.pitch;
        const float c=std::cos(yaw),s=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
        auto rotate=[&](float& x,float& y,float& z) {
            const float lateral=sx*x+sy*y,forward=sy*x-sx*y;
            const float u=lateral*c+forward*s,v=forward*c-lateral*s;
            const float f=v*cp-z*sp;
            z=v*sp+z*cp;
            x=sx*u+sy*f;
            y=sy*u-sx*f;
        };
        for(size_t i=0;i<side.size();++i)if(side[i]) {
            const auto& center=eyes[side[i]-1];
            auto& p=pose[i];
            float x=p.x-center.x,y=p.y-center.y,z=p.z-center.z;
            rotate(x,y,z);
            p.x=center.x+x;
            p.y=center.y+y;
            p.z=center.z+z;
            if(p.hasNormal)rotate(p.nx,p.ny,p.nz);
            if(p.hasPs2Normal)rotate(p.ps2Nx,p.ps2Ny,p.ps2Nz);
        }
    }

    void aim(std::vector<CModelPoint>& pose,const std::vector<CGaze>& cast) const {
        const float dx=eyes[0].x-eyes[1].x,dy=eyes[0].y-eyes[1].y;
        const float span=std::hypot(dx,dy);
        if(!(span>.025f&&span<.105f))return;
        const float sx=dx/span,sy=dy/span;
        float yaw=0,pitch=0,total=0;
        for(const auto& other:cast) {
            if(other.side.empty())continue;
            const float x=other.mid.x-mid.x,y=other.mid.y-mid.y,z=other.mid.z-mid.z;
            const float range=std::hypot(x,y);
            if(!(range>.33f&&range<7.f&&std::abs(z)<range*.66f))continue;
            const float facing=(sy*x-sx*y)/range;
            if(facing<=.57f)continue;
            const float weight=(facing-.57f)*(facing-.57f)*(7.f-range)/range;
            yaw+=weight*(sx*x+sy*y)/range;
            pitch+=weight*z/range;
            total+=weight;
        }
        if(!(total>0))return;
        // # Small residual only. Keep the animated eye pose and blink timing.
        yaw=std::clamp(.32f*yaw/(total+.025f),-.135f,.135f);
        pitch=std::clamp(.24f*pitch/(total+.025f),-.07f,.07f);
        const float c=std::cos(yaw),s=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
        auto rotate=[&](float& x,float& y,float& z) {
            const float lateral=sx*x+sy*y,forward=sy*x-sx*y;
            const float u=lateral*c+forward*s,v=forward*c-lateral*s;
            const float f=v*cp-z*sp;
            z=v*sp+z*cp;
            x=sx*u+sy*f;
            y=sy*u-sx*f;
        };
        for(size_t i=0;i<side.size();++i)if(side[i]) {
            const auto& center=eyes[side[i]-1];
            auto& p=pose[i];
            float x=p.x-center.x,y=p.y-center.y,z=p.z-center.z;
            rotate(x,y,z);
            p.x=center.x+x;
            p.y=center.y+y;
            p.z=center.z+z;
            if(p.hasNormal)rotate(p.nx,p.ny,p.nz);
            if(p.hasPs2Normal)rotate(p.ps2Nx,p.ps2Ny,p.ps2Nz);
        }
    }
};

#include "src/animation/Blink.h"

static bool BlinkPose(const CModelFile& model,const std::vector<CModelPoint>& pose,
    float closure,std::vector<CModelPoint>& result) {
    const auto& weights=model.previewSkinWeights();
    if(closure<=0.f||weights.size()!=pose.size())return false;
    std::vector<int> lids;
    for(const auto& bone:model.armatureBones()) {
        const auto name=normalizeMaterialTextureName(bone.name);
        lids.push_back(name=="lowlidjnt"?-1:
            name=="l_lidjnt"||name=="r_lidjnt"||name=="llidjnt"||name=="rlidjnt"?1:0);
    }
    CGaze gaze;
    const bool eyes=gaze.sample(model,pose);
    if(!eyes&&std::none_of(lids.begin(),lids.end(),[](int lid){return lid!=0;})) {
        // # Conventional Z-up pedestrian rigs use a single head joint.
        const auto& bind=model.previewPoints();
        if(bind.size()!=pose.size())return false;
        const auto& bones=model.armatureBones();
        size_t head=0;
        while(head<bones.size()&&normalizeMaterialTextureName(bones[head].name)!="head")++head;
        if(head==bones.size())return false;
        float left=1.e6f,right=-1.e6f,front=1.e6f,back=-1.e6f,bottom=1.e6f,top=-1.e6f;
        std::vector<size_t> face;
        for(size_t i=0;i<weights.size();++i) {
            const auto& skin=weights[i];
            for(uint32_t j=0;j<skin.influenceCount&&j<skin.MaxInfluences;++j) {
                const auto& w=skin.influences[j];
                if(w.boneIndex!=head||w.weight<.65f)continue;
                const auto& p=bind[i];
                left=std::min(left,p.x);
                right=std::max(right,p.x);
                front=std::min(front,p.y);
                back=std::max(back,p.y);
                bottom=std::min(bottom,p.z);
                top=std::max(top,p.z);
                face.push_back(i);
                break;
            }
        }
        const float width=right-left,height=top-bottom,depth=back-front;
        if(width<.125f||width>.235f||height<.17f||height>.29f||depth<.14f||depth>.28f)return false;
        const float eyeLine=top-.43f*height;
        for(const size_t i:face) {
            const auto& p=bind[i];
            const float lateral=std::abs(p.x-.5f*(left+right))/width;
            const float dz=p.z-eyeLine;
            if(lateral<.055f||lateral>.305f||p.y>front+.22f*depth||std::abs(dz)>.016f)continue;
            const float taper=std::clamp((.016f-std::abs(dz))/.008f,0.f,1.f);
            if(result.empty())result=pose;
            result[i].z-=std::clamp(dz+.002f,-.003f,.009f)*taper*closure;
        }
        return !result.empty();
    }

    for(size_t i=0;i<pose.size();++i) {
        const auto& skin=weights[i];
        float amount=0;
        for(uint32_t j=0;j<skin.influenceCount&&j<skin.MaxInfluences;++j) {
            const auto& w=skin.influences[j];
            if(w.boneIndex<lids.size())amount+=float(lids[w.boneIndex])*w.weight;
        }
        if(amount==0.f)continue;
        const auto& p=pose[i];
        float shift=amount>0.f?-.011f*amount:-.0035f*amount;
        if(eyes) {
            const auto distance=[&](const CGaze::Center& c){return std::hypot(p.x-c.x,p.y-c.y);};
            const auto& eye=distance(gaze.eyes[0])<distance(gaze.eyes[1])?gaze.eyes[0]:gaze.eyes[1];
            const float gap=eye.z-.002f-p.z;
            shift=amount>0.f?std::clamp(gap,shift,0.f):std::clamp(gap,0.f,shift);
        }
        if(result.empty())result=pose;
        result[i].z+=closure*shift;
    }
    return !result.empty();
}

static void syncVcsCutsceneView() {
    const auto& world=gMissionEnvironment;
    const auto& camera=world.camera;
    if(!gActive||!camera.active||!camera.positionSet||!camera.targetSet)return;
    const bool nativeShot=world.cutscene.playing&&camera.cutsceneOwned;
    const bool scriptedIntro=world.introMissionProtected&&!world.cutscene.playing;
    if(!nativeShot&&!scriptedIntro)return;
    if(scriptedIntro&&gCamera.initialized&&
       std::hypot(gCamera.eye.x-camera.x,gCamera.eye.y-camera.y)<120.f)return;
    const float dx=camera.targetX-camera.x,dy=camera.targetY-camera.y,dz=camera.targetZ-camera.z;
    const float horizontal=std::hypot(dx,dy);
    const float distance=std::hypot(horizontal,dz);
    if(!std::isfinite(distance)||distance<.0001f)return;
    auto& view=gCamera;
    view.initialized=true;
    view.vehicleCameraActive=false;
    view.aimLocked=false;
    view.eye={camera.x,camera.y,camera.z};
    view.target={camera.targetX,camera.targetY,camera.targetZ};
    if(horizontal>.0001f)view.yaw=std::atan2(dy,dx)*57.295779513f;
    view.pitch=std::atan2(dz,horizontal)*57.295779513f;
}

static void UpdateDebugMenuInput() {
    if(gDebugMenu.IsOpen()) {
        gDebugMenuOpen=true;
        return;
    }
    if(!gDebugMenuOpen)return;
    // # Let go of the menu keys before returning to the game.
    for(int key:{VK_SHIFT,VK_RETURN,VK_ESCAPE,VK_BACK,VK_SPACE,VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN,VK_LBUTTON})
        if(GetAsyncKeyState(key)&0x8000)return;
    gDebugMenuOpen=false;
    ResetFrontendKeyboard();
}

static bool DebugMenuKey(UINT message,WPARAM key,LPARAM flags) {
    if(!gDearImGuiReady||!gPreview||message<WM_KEYFIRST||message>WM_KEYLAST)return false;
    if(message==WM_KEYDOWN&&key==VK_RETURN&&(GetKeyState(VK_SHIFT)&0x8000)) {
        if(!(flags&(1LL<<30))) {
            gDebugMenu.Toggle();
            UpdateDebugMenuInput();
            gVehicleKeyPressed=false;
            gVehicleButton.suspend();
            SuspendWeaponKeys();
            CCameraInput unused{};
            ReadPcAimMouse(gPreview,false,unused);
            SetFocus(gPreview);
            InvalidateRect(gPreview,nullptr,FALSE);
        }
        return true;
    }
    if(!gDebugMenuOpen)return false;
    if(message!=WM_KEYDOWN||key!=VK_RETURN||!(flags&(1LL<<30)))
        ImGui_ImplWin32_WndProcHandler(gPreview,message,key,flags);
    InvalidateRect(gPreview,nullptr,FALSE);
    return true;
}

static const char* ApplyDebugShader() {
    if(!VcsDx::prepareShaderProfile(gDebugMenu.Profile())) {
        setStatus(widen(VcsDx::error()));
        return "Could not load that shader. The previous shader is still in use.";
    }
    stopStoriesShaderProgram();
    syncVcsConsoleLighting();
    if(!VcsDx::active()) {
        for(auto kind:{eShaderKind::World,eShaderKind::Vehicle,eShaderKind::Pedestrian,
                       eShaderKind::Vegetation,eShaderKind::Generic}) {
            if(!buildStoriesShaderProgram(kind)) {
                setStatus(widen(gStoriesShaderStatus));
                return "Could not load that shader. The previous shader is still in use.";
            }
        }
    }
    setOpenGlRenderMode(eOpenGlRenderMode::Stories);
    return nullptr;
}

static void DrawDebugMenu() {
    static const char* warning=nullptr;
    static double clearWarning=0;
    const int previous=gDebugMenu.Profile();
    CDebugGame game{gRuntime,gMissionEnvironment,gDtzArchive,gGameScm,
        gMissionProgram,gMissionVm,gCamera,gNativeVehicles,
        gNativePedestrians,gVehicleAssets,gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ,
        gPlayerHeading,gActive};
    DrawDebugInfo(game);
    if(gDebugMenu.IsOpen()) {
        gDebugMenu.Prepare(game);
        gDebugMenu.AddValue("Render", "Window mode", gFullScreenWindow ? "Full screen" : "Bordered",
            [](int) { PostMessageW(gMainWindow, kToggleWindowMode, 0, 0); });
#ifdef REVCS_ENABLE_DIRECTX
        static int nextRenderer = VcsDx::savedRenderer();
        gDebugMenu.AddValue("Render", "Renderer on next start",
            nextRenderer == 1 ? "DirectX 9" : "DirectX 11", [](int) {
                const int choice = nextRenderer == 1 ? 2 : 1;
                if (VcsDx::saveRenderer(choice)) {
                    nextRenderer = choice;
                    gDebugMenu.Message("Restart the game to use this setting.");
                } else {
                    gDebugMenu.Message("Could not save the renderer setting.");
                }
            });
#endif
    }
    gDebugMenu.Draw();
    UpdateDebugMenuInput();
    if(gDebugMenu.Profile()!=previous) {
        warning=ApplyDebugShader();
        if(warning) {
            gDebugMenu.SetProfile(previous);
            syncVcsConsoleLighting();
            clearWarning=ImGui::GetTime()+5.0;
        }
    }
    if(warning&&ImGui::GetTime()<clearWarning) {
        auto* draw=ImGui::GetForegroundDrawList();
        const auto size=ImGui::GetIO().DisplaySize;
        const float width=std::max(80.0f,size.x-48.0f);
        const auto text=ImGui::CalcTextSize(warning,nullptr,false,width);
        const ImVec2 position(24.0f,size.y-text.y-24.0f);
        draw->AddRectFilled(ImVec2(16.0f,position.y-8.0f),ImVec2(32.0f+text.x,size.y-16.0f),IM_COL32(0,0,0,225));
        draw->AddText(nullptr,0.0f,position,IM_COL32_WHITE,warning,nullptr,width);
    }
}

#include "Hud.h"
static bool initializeOpenGlPreview(HWND hwnd) {
    if (gOpenGlReady) return true;

    HDC dc = GetDC(hwnd);
    if (!dc) return false;

#ifdef REVCS_ENABLE_DIRECTX
    if (VcsDx::requested())
        gOpenGlContext = wglCreateContext(dc);
#else
    {
        PIXELFORMATDESCRIPTOR pfd = {};
        pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 24;
        pfd.cStencilBits = 8;
        pfd.iLayerType = PFD_MAIN_PLANE;

        if (GetPixelFormat(dc) == 0) {
            const int pixelFormat = ChooseAntialiasedPixelFormat(dc, pfd);
            if (pixelFormat == 0 ||
                !DescribePixelFormat(dc, pixelFormat, sizeof(pfd), &pfd) ||
                !SetPixelFormat(dc, pixelFormat, &pfd)) {
                ReleaseDC(hwnd, dc);
                return false;
            }
        }
        gOpenGlContext = wglCreateContext(dc);
    }
#endif

    if (!gOpenGlContext) {
        ReleaseDC(hwnd, dc);
        return false;
    }

    if (!wglMakeCurrent(dc, gOpenGlContext)) {
        wglDeleteContext(gOpenGlContext);
        gOpenGlContext = nullptr;
        ReleaseDC(hwnd, dc);
        return false;
    }

    gViewportSwapConfigurationDirty=true;
    gViewportSwapSynchronized=false;
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_NORMALIZE);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    glClearColor(0.115f, 0.120f, 0.128f, 1.0f);
    initializeVcsDearImGui(hwnd);

    buildStoriesShaderProgram(eShaderKind::Generic);

    wglMakeCurrent(nullptr, nullptr);
    ReleaseDC(hwnd, dc);
    gOpenGlReady = true;
    return true;
}

static void releaseVcsGpuTextureCaches();

static void releaseAeroWater(HGLRC context);

static void destroyOpenGlPreview() {
    if (gOpenGlContext) {
        HDC dc = gPreview ? GetDC(gPreview) : nullptr;
        if (dc) wglMakeCurrent(dc, gOpenGlContext);
        gWorldGpuTimer.release(wglGetCurrentContext()==gOpenGlContext);
        if (wglGetCurrentContext() == gOpenGlContext) {
            gStoriesSky.releaseNativeFlareGpu();
            gWeaponFinish.release();
            gHdPalms.release();
            BlimpGraphics::release();
            gManual.close();
            gManual.releaseTexture();
            gPs2PostEffects.release(wglGetCurrentContext());
            gUnderwater.release(wglGetCurrentContext());
            releaseAeroWater(wglGetCurrentContext());
            gFxaa.release(wglGetCurrentContext());
            gTextureQuality.reset();
            releaseVcsGpuTextureCaches();
        }
        if (gDearImGuiReady) {
            if (gPreview) KillTimer(gPreview, 0x4C53u);
            ImGui_ImplOpenGL2_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            gDearImGuiReady = false;
        }
        if (gCutsceneTexture != 0) {
            if (wglGetCurrentContext() == gOpenGlContext)
                glDeleteTextures(1, &gCutsceneTexture);
            gCutsceneTexture = 0;
        }
        if (gArchiveTexturePreviewId != 0) {
            if (wglGetCurrentContext() == gOpenGlContext)
                glDeleteTextures(1, &gArchiveTexturePreviewId);
            gArchiveTexturePreviewId = 0;
        }
        gArchiveTexturePreviewIndex = -1;
        gArchiveTexturePreviewHeaderOffset = 0;
        gArchiveTexturePreviewWidth = 0;
        gArchiveTexturePreviewHeight = 0;
        releaseVcsVehicleVolumes();
        gUltraLowParticleProgram.release();
        destroyAeroDeferred();clearAeroNormals();releaseAero();
        for(auto& shader:gStoriesShaderPrograms) {
            if(shader.program&&pglDeleteProgram)pglDeleteProgram(shader.program);
            shader={};
        }
        if (gCtwShaderProgram && pglDeleteProgram) pglDeleteProgram(gCtwShaderProgram);
        gCtwShaderProgram = 0;
        gCtwShaderError.clear();
        gStoriesShaderProgram = 0;
        gStoriesShaderReady = false;
        gStoriesShaderTried = false;
        gAeroTessellationActive = false;
        pglPatchParameteri = nullptr;
        if (dc) {
            wglMakeCurrent(nullptr, nullptr);
            ReleaseDC(gPreview, dc);
        } else {
            wglMakeCurrent(nullptr, nullptr);
        }
        wglDeleteContext(gOpenGlContext);
        gOpenGlContext = nullptr;
    }
    gOpenGlReady = false;
}

static void setPerspectiveProjection(double fovDegrees, double aspect, double zNear, double zFar) {
    const double pi = 3.14159265358979323846;
    double f = 1.0 / std::tan((fovDegrees * pi / 180.0) * 0.5);

    double matrix[16] = {};
    matrix[0] = f / aspect;
    matrix[5] = f;
    matrix[10] = (zFar + zNear) / (zNear - zFar);
    matrix[11] = -1.0;
    matrix[14] = (2.0 * zFar * zNear) / (zNear - zFar);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixd(matrix);
    const bool invertedMap=gActive && gMissionEnvironment.invertedMap;
    if (invertedMap) glScalef(-1.0f,1.0f,1.0f);
    glFrontFace(invertedMap?GL_CW:GL_CCW);
}

static void setStoriesViewportClearColor() {
    syncVcsConsoleLighting();
    if(gActive)glClearColor(0,0,0,1);
    else glClearColor(0.115f, 0.120f, 0.128f, 1.0f);
}

static void applyVcsPlayerView();

static void drawStoriesViewportSky(float radius) {
    SkyboxEnabled=gDisplaySettings.skybox;
    gStoriesSky.setUltraHighSkybox(SkyboxEnabled&&gAeroEnabled&&gAeroQuality==4);
    syncVcsConsoleLighting();
    if (gOpenGlRenderMode != eOpenGlRenderMode::Stories || !gStoriesSky.isEnabled()) return;
    stopStoriesShaderProgram();
    if(gActive&&gPlayerCameraEnabled) {
        gStoriesSky.setNativeArea(unsigned(gRuntime.visibleArea));
        const auto& scriptCamera=gMissionEnvironment.camera;
        float nativeFieldOfView=scriptCamera.active?scriptCamera.fieldOfView:
            gCamera.firstPersonOnFoot||gCamera.manualAimActive||gCamera.aimLocked||gCamera.vehicleCameraActive||
                gCamera.idle.controller.active?
                gCamera.fieldOfView:70.0f;
        nativeFieldOfView=VcsCameraFieldOfView(
            nativeFieldOfView,scriptCamera.vcsFieldOfViewOverride);
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        applyVcsPlayerView();
        const auto eye=WorldCameraEye();
        const auto& player=gRuntime.playerPosition;
        gStoriesSky.updateNativeLightning(gMissionEnvironment.nativeFrameCounter,
            gMissionEnvironment.gameMilliseconds,{eye.x,eye.y,eye.z},{player.x,player.y,player.z});
        const bool showWeatherBow=!gRuntime.playerWater.underwater&&
            !gMissionEnvironment.cutscene.playing&&
            !VcsSceneInterior(gDtzArchive.nativeWorld(),gRuntime.visibleArea,
                gMissionEnvironment.area,eye);
        gStoriesSky.drawBackground({},radius,true,nativeFieldOfView,std::nullopt,showWeatherBow);
        glPopMatrix();
    } else {
        gStoriesSky.setNativeArea(0);
        gStoriesSky.drawBackground(skyRotationFromModelRotation(gModelViewRotation),radius,false,0.0f,
            gActive?std::nullopt:std::optional<uint32_t>(GetTickCount()));
    }
}

#include "AreaFiles.h"
#include "WorldLoader.h"
static void drawVcsBoundingBox(CVector low,CVector high) {
    glColor3f(1.0f,.77f,.26f);
    glBegin(GL_LINES);
    VcsBoxLines(low,high,[](const auto& point){glVertex3f(point.x,point.y,point.z);});
    glEnd();
}

static void drawVcsBoundingSphere(const CVector& center,float radius) {
    if(!std::isfinite(center.x)||!std::isfinite(center.y)||!std::isfinite(center.z)||
       !std::isfinite(radius)||radius<=0)return;
    glColor3f(.95f,.4f,1.0f);
    glBegin(GL_LINES);
    for(unsigned axis=0;axis<3;++axis)for(unsigned segment=0;segment<32;++segment) {
        for(unsigned endpoint=0;endpoint<2;++endpoint) {
            const float angle=float(segment+endpoint)*6.28318530718f/32.0f;
            const float a=radius*std::cos(angle),b=radius*std::sin(angle);
            auto point=center;
            if(axis==0){point.x+=a;point.y+=b;}
            else if(axis==1){point.x+=a;point.z+=b;}
            else{point.y+=a;point.z+=b;}
            glVertex3f(point.x,point.y,point.z);
        }
    }
    glEnd();
}

#include "src/platform/windows/render/Collision.h"
#include "src/platform/windows/render/WaterAndEffects.h"
#include "src/platform/windows/render/Markers.h"
#include "src/platform/windows/game/ScriptModels.h"
static bool SolidFixtureModel(int32_t model);
static bool TreeModel(int32_t model);
static void bindVcsTreeCutout(bool textured,int reference);
#include "src/platform/windows/render/ScriptObjects.h"

#include "src/platform/windows/render/Environment.h"
#include "src/platform/windows/render/Actors.h"
#include "src/platform/windows/render/World.h"
#include "src/platform/windows/render/MapPreview.h"
#include "src/platform/windows/game/Game.h"

static LRESULT CALLBACK previewProcImpl(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if(gLoading&&((msg>=WM_KEYFIRST&&msg<=WM_KEYLAST)||
        (msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST)||msg==WM_INPUT))return 0;
    if(DebugMenuKey(msg,wParam,lParam))return 0;
    if(gDebugMenuOpen&&msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST) {
        if(gDearImGuiReady)ImGui_ImplWin32_WndProcHandler(hwnd,msg,wParam,lParam);
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    }
    if (gManual.isOpen() && gDearImGuiReady && msg >= WM_KEYFIRST && msg <= WM_KEYLAST) {
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    if((msg==WM_KILLFOCUS||msg==WM_CANCELMODE||msg==WM_DESTROY||
        (msg==WM_CAPTURECHANGED&&reinterpret_cast<HWND>(lParam)!=hwnd))&&gPcAimMouseActive) {
        CCameraInput unused{};
        ReadPcAimMouse(hwnd,false,unused);
    }
    if(msg==WM_SIZE)CLoadingScreen::resizePanel();
    if(gActive&&msg==WM_KEYDOWN&&wParam==VK_F12&&!(lParam&(1LL<<30))) {
        gGalleryCaptureRequested=true;
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    }
    if(gRemapOpen && msg>=WM_KEYFIRST && msg<=WM_KEYLAST) {
        if(gDearImGuiReady)ImGui_ImplWin32_WndProcHandler(hwnd,msg,wParam,lParam);
        return 0;
    }
    if (gActive && !gDebugMenuOpen &&
        ((msg == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_KEYMENU) ||
         ((msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) && wParam == VK_MENU))) return 0;

    if(!gRuntime.pauseMenu&&!gDebugMenuOpen&&msg==WM_KEYDOWN&&(wParam==VK_ESCAPE||wParam==VK_RETURN||wParam==VK_SPACE)&&
        !(lParam&(1LL<<30))&&skipVcsCutscene()) {
        InvalidateRect(hwnd,nullptr,FALSE);return 0;
    }
    if(gActive && msg==WM_KEYDOWN && wParam==VK_ESCAPE) {
        if(gGameStart.pending()||gLoading)return 0;
        if(gDearImGuiReady&&ImGui::GetIO().WantTextInput) {
            ImGui_ImplWin32_WndProcHandler(hwnd,msg,wParam,lParam);
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(gRuntime.pauseMenu&&gDearImGuiReady&&ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)) {
            ImGui_ImplWin32_WndProcHandler(hwnd,msg,wParam,lParam);
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(gGameMenu.open()) {
            if(gDearImGuiReady&&(ImGui::GetIO().WantTextInput||ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId))) {
                ImGui_ImplWin32_WndProcHandler(hwnd,msg,wParam,lParam);
                InvalidateRect(hwnd,nullptr,FALSE);return 0;
            }
            if((lParam&(1LL<<30))==0)gGameMenu.back(WindowsMenuServices());
            InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(gDtzArchive.gameVariant()==eDtzGameVariant::Vcs&&gRuntime.pauseMenu&&
            !gRetailFrontend.pages.empty()&&!gRetailFrontend.masterFocus) {
            if((lParam&(1LL<<30))==0) {
                // # A new keydown already proves the opening press was released.
                if(!gFrontend&&!gMissionEnvironment.saveMenuRequested&&
                    gRetailFrontend.activePage=="MAP_PAGE") {
                    ResumeFromPauseMenu();
                    InvalidateRect(hwnd,nullptr,FALSE);
                    return 0;
                }
                if(gFrontend&&!MenuInputReady())return 0;
                gFrontendKeyHeld[6]=true;
                RetailFrontendTrigger("TRIGGER_CANCEL_PRESSED",RetailFrontendAction);
            }
            return 0;
        }
        if(gFrontend)return 0;
        if((lParam&(1LL<<30))==0&&gRuntime.pauseMenu) {
            ResumeFromPauseMenu();
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if((lParam&(1LL<<30))==0&&!gMissionEnvironment.pauseMenuDisabled&&
            (!gMissionEnvironment.widescreen||gMissionEnvironment.allowPauseInWidescreen)) {
            OpenPauseMenu();
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    }
    if (gActive && !DebugFreeCamera() && msg == WM_KEYDOWN &&
        (wParam == VK_OEM_4 || wParam == VK_OEM_6) &&
        !gRuntime.paused && !gRuntime.pauseMenu && !gRemapOpen &&
        !gGameMenu.open() && !gMissionEnvironment.cutscene.playing &&
        (gController.mode != eControllerMode::Current ||
            (int(wParam) != gController.pcKey('R') && int(wParam) != gController.pcKey('Q') &&
             int(wParam) != gController.pcKey('E'))) &&
        gRuntime.occupiedVehicle >= 0 && !gDebugMenuOpen &&
        !gRadioTracks.empty()) {
        if ((lParam & (1LL << 30)) == 0) {
            cycleVcsPlayTestRadio(wParam==VK_OEM_6?1:-1);
        }
        return 0;
    }
    if (gDearImGuiReady) {
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);
        const ImGuiIO& io = ImGui::GetIO();
        const bool pointerMessage = msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN ||
            msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP ||
            msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL;
        const bool keyboardMessage = msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR;
        if ((pointerMessage && io.WantCaptureMouse) || (keyboardMessage && io.WantCaptureKeyboard)) {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
    }
    if ((msg == WM_TIMER && wParam == 0x4C53u) || msg == kVcsViewportFrameMessage) {
        return gSaveSlotsOpen ? 0 : processVcsFrame(hwnd, msg);
    }
    if (msg == WM_ERASEBKGND) {
        return 1;
    }
    if (msg == WM_PAINT) {
        if (gSaveSlotsOpen) {
            ValidateRect(hwnd, nullptr);
            return 0;
        }
        if (gStartupGraphicsPending) {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(hwnd, &paint);
            if (dc) FillRect(dc, &paint.rcPaint, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(hwnd, &paint);
            return 0;
        }
        if(gLoading&&gLoadingPanel&&IsWindowVisible(gLoadingPanel)) {
            ValidateRect(hwnd,nullptr);
            return 0;
        }
        if (gPreviewPaintActive) { ValidateRect(hwnd, nullptr); return 0; }
        struct CPaintScope {
            CPaintScope() { gPreviewPaintActive = true; }
            ~CPaintScope() { gPreviewPaintActive = false; }
        } paintScope;
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        VcsDx::setInspectionRendering(false);
        VcsDx::setDirectGameplayRendering(gActive && !gAdvancedDx11Gameplay &&
            (gDebugMenu.Profile() == 2 || gDebugMenu.Profile() == 3));
        if ((gFrontendBootPending && !gActive) ||
            (gGameMode && gGameStart.pending())) {
            if((gOpenGlReady||initializeOpenGlPreview(hwnd))&&
                wglMakeCurrent(dc,gOpenGlContext)) {
                glViewport(0,0,std::max<LONG>(1,rc.right-rc.left),
                    std::max<LONG>(1,rc.bottom-rc.top));
                stopStoriesShaderProgram();
                glDisable(GL_SCISSOR_TEST);
                glDisable(GL_BLEND);
                glDisable(GL_ALPHA_TEST);
                glDisable(GL_DEPTH_TEST);
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                glDepthMask(GL_TRUE);
                glClearColor(0.0f,0.0f,0.0f,1.0f);
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                renderVcsDearImGui(dc);
                wglMakeCurrent(nullptr,nullptr);
            }
            EndPaint(hwnd,&ps);
            return 0;
        }
        if (gMode == eMode::DtzArchive)
            drawDtzLeeds2dfxPreviewOpenGl(hwnd, dc, rc);
        else
            FillRect(dc, &rc, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        EndPaint(hwnd, &ps);
        return 0;
    }
    if(gFrontendBootPending&&!gOpeningMovies.active()&&
        msg==WM_KEYDOWN&&(wParam==VK_UP||wParam==VK_DOWN||
        wParam==VK_LEFT||wParam==VK_RIGHT||wParam==VK_RETURN||
        wParam==VK_BACK||wParam==VK_ESCAPE))return 0;
    if (gPlayerCameraEnabled && (msg == WM_KEYDOWN || msg == WM_KEYUP)) return 0;
    if (gActive && !gDebugMenuOpen && msg == WM_LBUTTONDOWN) {
        SetFocus(hwnd);
        return 0;
    }
    if (gActive && (msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP)) return 0;
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK previewProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam) {
    try { return previewProcImpl(hwnd,msg,wParam,lParam); }
    catch(const std::bad_alloc&) { FatalMemoryError(); }
    catch(const std::exception& error) {
        gActive=false;gWorldLevel=0;gPlayerCameraEnabled=false;
        char message[4096]{};
        snprintf(message,sizeof(message),"reVCS error\nPhase: %s\nWindows message: 0x%X\nException: %s\n",
            gCrashStage.load(std::memory_order_relaxed),unsigned(msg),error.what());
        writeVcsPlayTestError(message);
        ValidateRect(hwnd,nullptr);
        MessageBoxA(hwnd,message,"reVCS",MB_OK|MB_ICONERROR);
        return 0;
    }
}

static void layoutChildren(HWND window) {
    if (!gPreview) return;
    RECT bounds{};
    GetClientRect(window, &bounds);
    MoveWindow(gPreview, 0, 0, bounds.right, bounds.bottom, TRUE);
    ShowWindow(gPreview, SW_SHOW);
}

static void refreshModeUi() {
    if (gPreview) InvalidateRect(gPreview, nullptr, FALSE);
}

static void BeginMenuLoading() {
    gMissionVm.vcsOpcodePlatform = gDtzArchive.isPsp() ? eVcsOpcodePlatform::Psp : eVcsOpcodePlatform::Ps2;
    const auto policy = std::launch::async | std::launch::deferred;
    MenuArtwork = std::async(policy, ReadMenuArtwork);
    WorldFiles = std::async(policy, ReadWorldFiles, std::cref(gDtzArchive));
}

// # Keep the stings playing while the game files open.
static bool UpdateStartup() {
    if (StartupFiles.valid()) {
        if (StartupFiles.wait_for(std::chrono::seconds(0)) == std::future_status::timeout)
            return true;
        CStartupFiles files;
        try {
            files = StartupFiles.get();
        } catch (const std::exception& exception) {
            files.error = exception.what();
        }
        if (!files.error.empty() || !files.game) {
            gOpeningMovies.stop();
            if (files.error.empty()) files.error = "Could not open the game archive.";
            MessageBoxW(gMainWindow, widen(files.error).c_str(), widen(GameTitle).c_str(), MB_OK | MB_ICONERROR);
            DestroyWindow(gMainWindow);
            return false;
        }
        gDtzArchive = std::move(*files.game);
        gRetailAssets = std::move(files.assets);
        gDebugMenu.SetDefault(gDtzArchive.isPsp());
        // # The full file list can find movies outside the usual folders.
        if (!gOpeningStarted && !gDisableStartupIntro) startVcsOpeningMovies();
        BeginMenuLoading();
        gWaitingForMenu = !gOpeningMovies.active();
    }
    if (gWaitingForMenu && !gOpeningMovies.active() &&
        (!MenuArtwork.valid() || MenuArtwork.wait_for(std::chrono::seconds(0)) != std::future_status::timeout))
        finishVcsOpeningMovies();
    return true;
}

#include "Window.h"
static HICON loadVcsIcon(HINSTANCE instance, int width, int height) {
    HICON icon = static_cast<HICON>(LoadImageW(
        instance,
        MAKEINTRESOURCEW(IDI_VCS),
        IMAGE_ICON,
        width,
        height,
        LR_DEFAULTCOLOR | LR_SHARED
    ));
    if (icon) return icon;
    return LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
}

#include "Timecycle.h"

static void stopVcsFrameClock() {
    gViewportFrameClockActive = false;
    gViewportPumpLastTime = 0;
    gViewportNextFrameTime = 0;
    gViewportObservedFrameTime = 0;
    if (gViewportFrameTimer) {
        CancelWaitableTimer(gViewportFrameTimer);
        CloseHandle(gViewportFrameTimer);
        gViewportFrameTimer = nullptr;
    }
    if (gViewportTimerResolutionChanged) {
        timeEndPeriod(1);
        gViewportTimerResolutionChanged = false;
    }
}

static void startVcsFrameClock() {
    stopVcsFrameClock();
    gViewportFrameTimer = CreateWaitableTimerExW(nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!gViewportFrameTimer) {
        gViewportFrameTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        gViewportTimerResolutionChanged = timeBeginPeriod(1) == TIMERR_NOERROR;
    }
}

static std::ofstream gPlayTrace;
static uint64_t gPlayTraceFrame=0;
static uint32_t gPlayDurationMilliseconds=0;

static std::string TraceString(const std::string& text) {
    std::string result="\"";
    constexpr char digits[]="0123456789abcdef";
    for(unsigned char character:text) {
        if(character=='\"'||character=='\\') {result+='\\';result+=char(character);}
        else if(character<32) {result+="\\u00";result+=digits[character>>4];result+=digits[character&15];}
        else result+=char(character);
    }
    result+='\"';return result;
}

static void traceVcsPlayFrame() {
    const auto& world=gMissionEnvironment;
    if(gPlayTrace.is_open()) {
        uint32_t radioMilliseconds=0;
        gRadioPlayer->playbackPositionMilliseconds(radioMilliseconds);
        const auto& voice=gNativeCutsceneAudio;
        const CVector eye=world.camera.active?
            CVector{world.camera.x,world.camera.y,world.camera.z}:gCamera.eye;
        const CVector target=world.camera.active?
            CVector{world.camera.targetX,world.camera.targetY,world.camera.targetZ}:gCamera.target;
        auto& output=gPlayTrace;
        output<<std::boolalpha<<std::setprecision(9)
            <<"{\"frame\":"<<++gPlayTraceFrame<<",\"game_ms\":"<<world.gameMilliseconds
            <<",\"graphics_ready_ms\":"<<gGraphicsReadyMs
            <<",\"first_sting_ms\":"<<gStingMs<<",\"first_intro_ms\":"<<gIntroMs
            <<",\"trace_monotonic_us\":"<<std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count()
            <<",\"simulation_ms\":"<<gFrameSimulationMilliseconds<<",\"previous_render_ms\":"<<gFrameRenderMilliseconds
            <<",\"previous_ps2_reflection_capture_ms\":"<<gPs2EnvironmentCaptureMilliseconds
            <<",\"previous_stages_valid\":"<<gFrameTracePreviousValid
            <<",\"previous_graphics_available\":"<<gFrameTraceStages.graphicsAvailable
            <<",\"previous_graphics_backend\":"<<TraceString(gFrameTraceStages.backend)
            <<",\"previous_console_profile\":"<<gFrameTraceStages.consoleProfile
            <<",\"previous_render_mode\":"<<gFrameTraceStages.renderMode
            <<",\"previous_shader_mode\":"<<TraceString(gFrameTraceStages.shaderMode)
            <<",\"previous_aero_enabled\":"<<gFrameTraceStages.aeroEnabled
            <<",\"previous_frame_budget_ms\":"<<gFrameTraceStages.frameBudgetMilliseconds
            <<",\"previous_gl_vendor\":"<<TraceString(gFrameTraceStages.glVendor)
            <<",\"previous_gl_renderer\":"<<TraceString(gFrameTraceStages.glRenderer)
            <<",\"previous_gl_version\":"<<TraceString(gFrameTraceStages.glVersion)
            <<",\"previous_viewport_width\":"<<gFrameTraceStages.viewportWidth
            <<",\"previous_viewport_height\":"<<gFrameTraceStages.viewportHeight
            <<",\"previous_world_draw_ms\":"<<gFrameTraceStages.worldDraw.milliseconds
            <<",\"previous_world_draw_calls\":"<<gFrameTraceStages.worldDraw.calls
            <<",\"previous_world_opaque_cpu_ms\":"<<gFrameTraceStages.worldOpaque.milliseconds
            <<",\"previous_world_resolve_cpu_ms\":"<<gFrameTraceStages.worldResolve.milliseconds
            <<",\"previous_world_forward_cpu_ms\":"<<gFrameTraceStages.worldForward.milliseconds
            <<",\"world_gpu_frames_ago\":"<<gFrameTraceStages.worldGpu.framesAgo
            <<",\"world_opaque_gpu_ms\":"<<(gFrameTraceStages.worldGpu.framesAgo?gFrameTraceStages.worldGpu.milliseconds[0]:-1.0)
            <<",\"world_resolve_gpu_ms\":"<<(gFrameTraceStages.worldGpu.framesAgo?gFrameTraceStages.worldGpu.milliseconds[1]:-1.0)
            <<",\"world_forward_gpu_ms\":"<<(gFrameTraceStages.worldGpu.framesAgo?gFrameTraceStages.worldGpu.milliseconds[2]:-1.0)
            <<",\"previous_world_instances\":"<<gFrameTraceStages.worldInstances
            <<",\"previous_world_triangles\":"<<gFrameTraceStages.worldTriangles
            <<",\"previous_world_textured_triangles\":"<<gFrameTraceStages.worldTexturedTriangles
            <<",\"previous_world_draw_commands\":"<<gFrameTraceStages.worldDrawCommands
            <<",\"previous_actors_ms\":"<<gFrameTraceStages.actors.milliseconds
            <<",\"previous_actors_calls\":"<<gFrameTraceStages.actors.calls
            <<",\"previous_actor_shadows_ms\":"<<gFrameTraceStages.actorShadows.milliseconds
            <<",\"previous_script_shadows_ms\":"<<gFrameTraceStages.scriptShadows.milliseconds
            <<",\"previous_script_coronas_ms\":"<<gFrameTraceStages.scriptCoronas.milliseconds
            <<",\"previous_environment_composition_ms\":"<<gFrameTraceStages.environmentComposition.milliseconds
            <<",\"previous_native_props_ms\":"<<gFrameTraceStages.nativeProps.milliseconds
            <<",\"previous_native_props_calls\":"<<gFrameTraceStages.nativeProps.calls
            <<",\"previous_native_owner_build_ms\":"<<gFrameTraceStages.nativeOwnerBuild.milliseconds
            <<",\"previous_native_selection_ms\":"<<gFrameTraceStages.nativeSelection.milliseconds
            <<",\"previous_native_stream_index_ms\":"<<gFrameTraceStages.nativeStreamIndex.milliseconds
            <<",\"previous_native_representation_ms\":"<<gFrameTraceStages.nativeRepresentation.milliseconds
            <<",\"previous_native_model_resolve_ms\":"<<gFrameTraceStages.nativeModelResolve.milliseconds
            <<",\"previous_native_compiled_ensure_ms\":"<<gFrameTraceStages.nativeCompiledEnsure.milliseconds
            <<",\"previous_native_actor_draw_ms\":"<<gFrameTraceStages.nativeActorDraw.milliseconds
            <<",\"previous_native_compiled_draw_ms\":"<<gFrameTraceStages.nativeCompiledDraw.milliseconds
            <<",\"previous_native_candidates\":"<<gFrameTraceStages.nativeCandidates
            <<",\"previous_native_models\":"<<gFrameTraceStages.nativeModels
            <<",\"previous_native_representation_checks\":"<<gFrameTraceStages.nativeRepresentationChecks
            <<",\"previous_native_represented\":"<<gFrameTraceStages.nativeRepresented
            <<",\"previous_native_missing_skips\":"<<gFrameTraceStages.nativeMissingSkips
            <<",\"previous_native_asset_hits\":"<<gFrameTraceStages.nativeAssetHits
            <<",\"previous_native_asset_attempts\":"<<gFrameTraceStages.nativeAssetAttempts
            <<",\"previous_native_name_failures\":"<<gFrameTraceStages.nativeNameFailures
            <<",\"previous_native_load_attempts\":"<<gFrameTraceStages.nativeLoadAttempts
            <<",\"previous_native_load_failures\":"<<gFrameTraceStages.nativeLoadFailures
            <<",\"previous_native_ensure_attempts\":"<<gFrameTraceStages.nativeEnsureAttempts
            <<",\"previous_native_ensure_known\":"<<gFrameTraceStages.nativeEnsureKnown
            <<",\"previous_native_ensure_failures\":"<<gFrameTraceStages.nativeEnsureFailures
            <<",\"previous_native_actor_drawn\":"<<gFrameTraceStages.nativeActorDrawn
            <<",\"previous_native_compiled_queued\":"<<gFrameTraceStages.nativeCompiledQueued
            <<",\"previous_present_ms\":"<<gFrameTraceStages.present.milliseconds
            <<",\"previous_present_calls\":"<<gFrameTraceStages.present.calls
            <<",\"previous_trace_io_ms\":"<<gFrameTraceStages.traceIo.milliseconds
            <<",\"previous_trace_io_calls\":"<<gFrameTraceStages.traceIo.calls
            <<",\"play_active\":"<<gActive<<",\"play_status\":"<<TraceString(gStatus)
            <<",\"script_state\":"<<int(gMissionVm.state)<<",\"pc\":"<<gMissionVm.pc
            <<",\"mission\":"<<gMissionProgram.activeMission()<<",\"fade\":"<<world.fadeAlpha
            <<",\"control\":"<<world.control<<",\"occupied_vehicle\":"<<gRuntime.occupiedVehicle
            <<",\"vehicle_action\":"<<int(gRuntime.vehicleAction)
            <<",\"diagnostic\":"<<TraceString(gMissionVm.diagnostic)
            <<",\"archive_status\":"<<TraceString(gDtzArchive.companionStatus())
            <<",\"cutscene\":"<<TraceString(world.cutscene.name)
            <<",\"cutscene_playing\":"<<world.cutscene.playing<<",\"cutscene_ms\":"<<world.cutscene.elapsedMilliseconds
            <<",\"cutscene_actors\":"<<gNativeCutscene.scene().actors().size()
            <<",\"audio_playing\":"<<(voice&&voice->started&&!voice->finished&&!voice->failed)
            <<",\"audio_ms\":"<<(voice?voice->playbackMilliseconds.load():0u)
            <<",\"audio_status\":"<<TraceString(gSoundStatus)
            <<",\"radio_channel\":"<<world.radioChannel<<",\"radio_position\":"<<world.radioPosition
            <<",\"radio_playing\":"<<gRadioPlayer->isPlaying()<<",\"radio_ms\":"<<radioMilliseconds
            <<",\"radio_status\":"<<TraceString(gRadioStatus)
            <<",\"player\":["<<gPlayerWorldX<<','<<gPlayerWorldY<<','<<gPlayerWorldZ<<']'
            <<",\"camera\":["<<eye.x<<','<<eye.y<<','<<eye.z<<']'
            <<",\"target\":["<<target.x<<','<<target.y<<','<<target.z<<"],\"vehicles\":[";
        bool first=true;
        for(const auto& [handle,vehicle]:world.missionVehicles) {
            if(!first)output<<',';first=false;
            output<<"{\"handle\":"<<handle<<",\"model\":"<<vehicle.model
                <<",\"deleted\":"<<vehicle.deleted<<",\"slot\":"<<vehicle.spawnedSlot
                <<",\"position\":["<<vehicle.x<<','<<vehicle.y<<','<<vehicle.z<<"]}";
        }
        output<<"],\"simulation_breakdown\":";
        WriteSimulationJson(output,gSimulationStages,gFrameSimulationMilliseconds,TraceString);
        output<<",\"background_errors\":[";first=true;
        for(const auto& error:gMissionProgram.threadErrors()) {
            if(!first)output<<',';first=false;output<<TraceString(error);
        }
        output<<"]}\n";
        output.flush();
    }
    if(gPlayDurationMilliseconds&&world.gameMilliseconds>=gPlayDurationMilliseconds)
        PostMessageW(gMainWindow,WM_CLOSE,0,0);
}

static bool nextVcsMessage(MSG& message) {
    static CMessageFairness messageFairness;
    for (;;) {
        if ((StartupFiles.valid() || gWaitingForMenu) && !UpdateStartup()) {
            message.wParam = 1;
            return false;
        }
        RECT viewport{};
        const bool visible = gViewportFrameTimer && gMainWindow && gPreview &&
            gDearImGuiReady && (!gLoading || gPreparingScene) && !IsIconic(gMainWindow) &&
            IsWindowVisible(gPreview) && GetClientRect(gPreview, &viewport) &&
            viewport.right > viewport.left && viewport.bottom > viewport.top;
        if (!visible) {
            messageFairness.reset();
            if (gViewportFrameClockActive) {
                CancelWaitableTimer(gViewportFrameTimer);
                gNativeTrafficLastTick = 0;
                gPlayerCameraLastTick = 0;
                gAnimLastTick = 0;
                gStoriesSkyLastTick = 0;
            }
            gViewportFrameClockActive = false;
            gViewportNextFrameTime = 0;
            const int result = GetMessageW(&message, nullptr, 0, 0);
            if (result < 0) message.wParam = 1;
            return result > 0;
        }

        const double now = FrameTimeSeconds();
        if (!gViewportFrameClockActive) {
            gViewportFrameClockActive = true;
            gViewportNextFrameTime = now;
            gViewportObservedFrameTime = gViewportLastFrameTime;
        } else if (gViewportObservedFrameTime != gViewportLastFrameTime) {
            // # A modal dialog may have dispatched the fallback viewport timer.
            gViewportNextFrameTime = gViewportSwapSynchronized?now:
                std::max(gViewportNextFrameTime,gViewportLastFrameTime+ViewportFrameSeconds());
            gViewportObservedFrameTime = gViewportLastFrameTime;
        }

        if (!gActive && PeekMessageW(&message, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE)) {
            gViewportPumpLastTime = FrameTimeSeconds();
            return message.message != WM_QUIT;
        }
        if (messageFairness.prioritizeInput(gActive, now >= gViewportNextFrameTime) &&
            PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE | PM_QS_INPUT)) {
            messageFairness.dispatchedInput();
            gViewportPumpLastTime = FrameTimeSeconds();
            return message.message != WM_QUIT;
        }

        if (now >= gViewportNextFrameTime && !gViewportFrameTickActive && !gPreviewPaintActive) {
            gViewportPumpLastTime = now;
            const bool measureStages=gFrameStageTraceEnabled;
            if(measureStages) gSimulationStages={};
            const double simulationStarted=FrameTimeSeconds();
            SendMessageW(gPreview, kVcsViewportFrameMessage, 0, 0);
            const double simulationFinished=FrameTimeSeconds();
            gFrameSimulationMilliseconds=(simulationFinished-simulationStarted)*1000.0;
            if(measureStages) {
                gSimulationStages.mission=gMissionProgram.activeMission();
                gSimulationStages.area=gRuntime.visibleArea;
                gSimulationStages.health=gRuntime.health;
                gSimulationStages.swimming=gRuntime.playerWater.active;
                gSimulationStages.cutscenePlaying=gMissionEnvironment.cutscene.playing;
            }
            CFrameTraceStage traceIo;
            {
                CFrameTraceScope<> traceTiming(gFrameStageTraceEnabled,traceIo);
                traceVcsPlayFrame();
            }
            if(gFrameStageTraceEnabled) {
                gFrameTraceStages={};
                gFrameTraceStages.traceIo=traceIo;
            }
            gViewportObservedFrameTime = gViewportLastFrameTime;
            if (gViewportFrameTimer && IsWindow(gPreview) && !IsIconic(gMainWindow)) {
                InvalidateRect(gPreview, nullptr, FALSE);
                UpdateWindow(gPreview);
            }
            gViewportPumpLastTime = FrameTimeSeconds();
            gFrameRenderMilliseconds=(gViewportPumpLastTime-simulationFinished)*1000.0;
            if(measureStages) {
                gFrameTraceStages.simulation=gSimulationStages;
                gFrameTraceStages.simulationMs=gFrameSimulationMilliseconds;
                gFrameTraceStages.renderMs=gFrameRenderMilliseconds;
                gFrameTraceLastComplete=gFrameTraceStages;
                gFrameTracePreviousValid=true;
            }
            gViewportNextFrameTime=NextPresentationTime(gViewportNextFrameTime,
                gViewportPumpLastTime,ViewportFrameSeconds(),gViewportSwapSynchronized);
            messageFairness.renderedFrame();
        }

        // # Return queued input between frames even when rendering exceeds the budget.
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            gViewportPumpLastTime = FrameTimeSeconds();
            return message.message != WM_QUIT;
        }
        if (!gViewportFrameTimer) continue;

        const double remaining = gViewportNextFrameTime - FrameTimeSeconds();
        if (remaining <= 0) continue;
        LARGE_INTEGER due{};
        due.QuadPart = -std::max<LONGLONG>(1, LONGLONG(std::ceil(remaining * 10000000.0)));
        if (!SetWaitableTimer(gViewportFrameTimer, &due, 0, nullptr, nullptr, FALSE)) {
            stopVcsFrameClock();
            continue;
        }
        if (MsgWaitForMultipleObjectsEx(1, &gViewportFrameTimer, INFINITE,
            QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_FAILED) {
            stopVcsFrameClock();
        }
    }
}

static int StartGame(HINSTANCE hInstance, int showCommand) {
    gLaunchTime = FrameTimeSeconds();
    SetProcessDPIAware();
    SDL_SetMainReady();
    gInstance = hInstance;
    int argc = 0;
    std::unique_ptr<LPWSTR, decltype(&LocalFree)> argv(
        CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
    const auto launch = ParseCommandLine(argc, argv.get());
    argv.reset();
    const auto title = widen(GameTitle);
    if (launch.error) {
        MessageBoxW(nullptr, launch.error, title.c_str(), MB_OK | MB_ICONERROR);
        return 2;
    }

    gCrashStage.store("Selecting renderer", std::memory_order_relaxed);
#ifdef REVCS_ENABLE_DIRECTX
    VcsDx::selectRenderer(launch.renderer);
#else
    if (launch.renderer && !launch.safeMode) {
        MessageBoxW(nullptr, L"This build does not include DirectX.", title.c_str(), MB_OK | MB_ICONERROR);
        return 1;
    }
#endif
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    gSafeGraphicsStartup = launch.safeMode;
    gAdvancedDx11Gameplay = launch.advancedDx11Gameplay;
    gDisableStartupIntro=gSafeGraphicsStartup;
    loadVcsAudioOutputPreference();
    recordVcsAudioBuild();
    UserFilesDirectory(true);
    std::string controlsError;
    if(!gController.loadBindings(ControlsDirectory(),controlsError))
        gStatus=controlsError;

    loadEmbeddedVcsTimecycle();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = mainProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"reVCS";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = loadVcsIcon(hInstance, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    wc.hIconSm = loadVcsIcon(hInstance, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    gMainWindow = CreateWindowExW(0, wc.lpszClassName, title.c_str(), FullScreenStyle,
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, hInstance, nullptr);
    if (!gMainWindow) {
        CoUninitialize();
        return 1;
    }

    ShowWindow(gMainWindow, showCommand == SW_SHOWMAXIMIZED ? SW_SHOWNORMAL : showCommand);
    UpdateWindow(gMainWindow);
    if (!launch.tracePath.empty()) {
        gPlayTrace.open(std::filesystem::path(launch.tracePath), std::ios::out | std::ios::trunc);
        if (!gPlayTrace) {
            MessageBoxW(gMainWindow, L"Could not open the requested trace file.", title.c_str(), MB_OK | MB_ICONERROR);
            DestroyWindow(gMainWindow);
            CoUninitialize();
            return 2;
        }
        gFrameTraceCommandLine = true;
        gFrameStageTraceEnabled = true;
    }
    gPlayDurationMilliseconds = launch.durationMilliseconds;
    auto archive = FindGameArchive(launch.gamePath, executableDirectory());
    if (archive.empty() && launch.gamePath.empty()) {
        std::vector<wchar_t> file(32768);
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = gMainWindow;
        dialog.lpstrTitle = title.c_str();
        dialog.lpstrFilter = L"Game archive (GAME.DTZ, GAME.BIN)\0*.dtz;*.bin\0";
        dialog.lpstrFile = file.data();
        dialog.nMaxFile = DWORD(file.size());
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) {
            DestroyWindow(gMainWindow);
            CoUninitialize();
            return 0;
        }
        archive = file.data();
    }

    if (archive.empty()) {
        MessageBoxW(gMainWindow, L"Could not find GAME.DTZ or GAME.BIN.", title.c_str(), MB_OK | MB_ICONERROR);
        DestroyWindow(gMainWindow);
        CoUninitialize();
        return 1;
    }

    // # Start the pad on the window thread before the movie opens the sound device.
    if (gController.mode == eControllerMode::Gamepad) gController.update(false);

    // # Let the first movie open while DirectX starts.
    gOpeningInput.reset();
    if (!gDisableStartupIntro) gOpeningMovies.begin(FindOpeningMovies(archive));
    gOpeningStarted = gOpeningMovies.active();
    StartupFiles = std::async(std::launch::async | std::launch::deferred, ReadStartupFiles, archive);

    gCrashStage.store("Initializing graphics device", std::memory_order_relaxed);
    if (!gPreview || !initializeOpenGlPreview(gPreview)) {
        gStartupGraphicsPending = false;
        const auto reason = widen(VcsDx::error());
        MessageBoxW(gMainWindow, reason.empty() ? L"Could not start the graphics driver." : reason.c_str(),
                    title.c_str(), MB_OK | MB_ICONERROR);
        DestroyWindow(gMainWindow);
        CoUninitialize();
        return 1;
    }
    gGraphicsReadyMs = LaunchMilliseconds();

    gMode = eMode::DtzArchive;
    ApplyWindowColour();
    const auto windowTitle = VcsDx::active()
        ? title + (VcsDx::direct3D11() ? L" - DirectX 11" : L" - DirectX 9") : title;
    SetWindowTextW(gMainWindow, windowTitle.c_str());
    SendMessageW(gMainWindow, WM_COMMAND, ID_VIEW_PLAY_TEST, 2);
    gStartupGraphicsPending = false;
    InvalidateRect(gPreview, nullptr, FALSE);
    startVcsFrameClock();
    MSG msg{};
    while (nextVcsMessage(msg)) {
        if(gLoading&&((msg.message>=WM_KEYFIRST&&msg.message<=WM_KEYLAST)||
            (msg.message>=WM_MOUSEFIRST&&msg.message<=WM_MOUSELAST)||msg.message==WM_INPUT))continue;
        if (msg.message == WM_SYSKEYDOWN && msg.wParam == VK_RETURN && (msg.lParam & (1LL << 29))) {
            if (!(msg.lParam & (1LL << 30))) {
                gWaitForInputRelease = true;
                PostMessageW(gMainWindow, kToggleWindowMode, 0, 0);
            }
            continue;
        }
        if(DebugMenuKey(msg.message,msg.wParam,msg.lParam))continue;
        if (gManual.isOpen() && gPreview && msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) {
            msg.hwnd = gPreview;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }
        if(!gRuntime.pauseMenu&&!gRemapOpen&&msg.message==WM_KEYDOWN&&(msg.wParam==VK_ESCAPE||msg.wParam==VK_RETURN||msg.wParam==VK_SPACE)&&
            !(msg.lParam&(1LL<<30))&&skipVcsCutscene()) {
            if(gPreview)InvalidateRect(gPreview,nullptr,FALSE);
            continue;
        }
        if(gActive&&!gRemapOpen&&gPreview&&
            (msg.message==WM_KEYDOWN||msg.message==WM_KEYUP)&&msg.wParam==VK_ESCAPE) {
            msg.hwnd=gPreview;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }
        if ((msg.message==WM_KEYDOWN||msg.message==WM_KEYUP) &&
            (msg.hwnd==gPreview||msg.hwnd==gMainWindow||IsChild(gPreview,msg.hwnd)) &&
            GetForegroundWindow()==gMainWindow && gActive && gPlayerCameraEnabled && !gFrontend && !gRemapOpen &&
            !gRuntime.paused && !gRuntime.pauseMenu && !gGameMenu.open() &&
            !gDebugMenuOpen && !DebugFreeCamera() && !gManual.isOpen() &&
            !gMissionEnvironment.cutscene.playing && 
            (!gDearImGuiReady||!GameplayUiKeyboardBlocked())) {
            const int key = int(msg.wParam);
            const bool pressed=msg.message==WM_KEYDOWN&&!(msg.lParam&(1LL<<30));
            if (pressed&&gController.isVehicleInteractionKey(key)) gVehicleKeyPressed = true;
            if (gController.mode == eControllerMode::Current) {
                if (pressed) {
                    const bool seated=gRuntime.occupiedVehicle>=0;
                    if (key==gController.pcKey('Q')) (seated?gDriveByLeft:gWeaponSwitch).press();
                    if (key==gController.pcKey('E')&&seated) gDriveByRight.press();
                    if (key==gController.pcKey('R')) (seated?gNextRadioStation:gReload).press();
                }
                // # Do not start toolbar navigation with the same arrows that move the player.
                if (key>=VK_LEFT&&key<=VK_DOWN&&
                    !gCutsceneActive&&!gScmCutsceneAnimationActive)
                    continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    stopVcsFrameClock();
    CoUninitialize();
    return int(msg.wParam);
}

static std::wstring CrashBasePath() {
    wchar_t tempDir[MAX_PATH] = {};
    DWORD tempLength = GetTempPathW(MAX_PATH, tempDir);
    std::wstring base = (tempLength > 0 && tempLength < MAX_PATH) ? std::wstring(tempDir) : L".";
    if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base += L"\\";
    base += L"reVCSCrash_" + std::to_wstring(GetCurrentProcessId());
    return base;
}

static std::string narrowForCrashReport(const std::wstring& value) {
    if (value.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), int(value.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string result(size_t(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), int(value.size()), result.data(), needed, nullptr, nullptr);
    return result;
}

static DWORD writeVcsMiniDump(const std::wstring& dumpPath, EXCEPTION_POINTERS* exceptionPointers) {
    HMODULE dbgHelp = LoadLibraryW(L"Dbghelp.dll");
    if (!dbgHelp) return GetLastError();
    using MiniDumpWriteDumpFn = BOOL (WINAPI *)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
        PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
    auto writer = reinterpret_cast<MiniDumpWriteDumpFn>(GetProcAddress(dbgHelp, "MiniDumpWriteDump"));
    if (!writer) { FreeLibrary(dbgHelp); return ERROR_PROC_NOT_FOUND; }
    HANDLE file = CreateFileW(dumpPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        FreeLibrary(dbgHelp);
        return error;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{};
    info.ThreadId = GetCurrentThreadId();
    info.ExceptionPointers = exceptionPointers;
    info.ClientPointers = FALSE;
    BOOL written = writer(GetCurrentProcess(), GetCurrentProcessId(), file,
        MINIDUMP_TYPE(MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory),
        exceptionPointers ? &info : nullptr, nullptr, nullptr);
    if (!written) {
        LARGE_INTEGER beginning{};
        if (SetFilePointerEx(file, beginning, nullptr, FILE_BEGIN) && SetEndOfFile(file))
            written = writer(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal,
                exceptionPointers ? &info : nullptr, nullptr, nullptr);
    }
    DWORD error = written ? ERROR_SUCCESS : GetLastError();
    if (!written && error == ERROR_SUCCESS) error = ERROR_WRITE_FAULT;
    LARGE_INTEGER bytes{};
    if (written && (!GetFileSizeEx(file, &bytes) || bytes.QuadPart < 32)) error = ERROR_WRITE_FAULT;
    if (error == ERROR_SUCCESS && !FlushFileBuffers(file)) error = GetLastError();
    CloseHandle(file);
    FreeLibrary(dbgHelp);
    if (error != ERROR_SUCCESS) DeleteFileW(dumpPath.c_str());
    return error;
}

static void writeVcsHandledCrash(const char* reason) noexcept {
    try {
        const std::wstring base = CrashBasePath();
        const DWORD dumpError = writeVcsMiniDump(base + L".dmp", nullptr);
        std::ofstream report{std::filesystem::path(base + L".txt"), std::ios::binary};
        report << "reVCS caught exception\r\n" << reason << "\r\nPhase: "
            << gCrashStage.load(std::memory_order_relaxed)
            << "\r\nAero enabled: " << (gAeroEnabled ? "yes" : "no")
            << "\r\nMinidump result (0 = saved): " << dumpError << "\r\n";
    } catch (...) {}
}

[[noreturn]] static void FatalMemoryError() noexcept {
    static LONG active=0;
    if(InterlockedExchange(&active,1)!=0)TerminateProcess(GetCurrentProcess(),ERROR_NOT_ENOUGH_MEMORY);
    MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
    GlobalMemoryStatusEx(&memory);
    if(gEmergencyMemory){
        VirtualFree(gEmergencyMemory,0,MEM_RELEASE);
        gEmergencyMemory=nullptr;
    }
    char report[768]{};
    snprintf(report,sizeof(report),
        "reVCS failed to allocate enough memory\nPhase: %s\nAvailable physical MiB: %llu\nAvailable commit MiB: %llu\n",
        gCrashStage.load(std::memory_order_relaxed),
        static_cast<unsigned long long>(memory.ullAvailPhys/(1024*1024)),
        static_cast<unsigned long long>(memory.ullAvailPageFile/(1024*1024)));
    writeVcsPlayTestError(report);
    writeVcsHandledCrash(report);
    MessageBoxW(nullptr, L"reVCS ran out of memory and must close.",
        L"reVCS", MB_OK | MB_ICONERROR | MB_TASKMODAL | MB_SETFOREGROUND);
    TerminateProcess(GetCurrentProcess(),ERROR_NOT_ENOUGH_MEMORY);
    ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
}

static void showVcsCatastrophicError(const std::wstring& message) {
    MessageBoxW(nullptr, message.c_str(), L"reVCS",
        MB_OK | MB_ICONERROR | MB_TASKMODAL);
}

static LONG WINAPI GameExceptionFilter(EXCEPTION_POINTERS* exceptionPointers) {
    const std::wstring basePath = CrashBasePath();
    const std::wstring textPath = basePath + L".txt";
    const std::wstring dumpPath = basePath + L".dmp";

    const EXCEPTION_RECORD* record = exceptionPointers ? exceptionPointers->ExceptionRecord : nullptr;
    const uintptr_t faultAddress = record ? reinterpret_cast<uintptr_t>(record->ExceptionAddress) : 0;

    MEMORY_BASIC_INFORMATION memoryInfo{};
    HMODULE faultModule = nullptr;
    std::wstring faultModulePath;
    uintptr_t moduleBase = 0;
    if (faultAddress != 0 && VirtualQuery(reinterpret_cast<LPCVOID>(faultAddress), &memoryInfo, sizeof(memoryInfo))) {
        faultModule = static_cast<HMODULE>(memoryInfo.AllocationBase);
        moduleBase = reinterpret_cast<uintptr_t>(faultModule);
        wchar_t moduleName[MAX_PATH] = {};
        if (faultModule && GetModuleFileNameW(faultModule, moduleName, MAX_PATH) > 0) faultModulePath = moduleName;
    }

    HANDLE file = CreateFileW(textPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        std::ostringstream text;
        text << "reVCS catastrophic error\r\n";
        text << "Aero enabled: " << (gAeroEnabled ? "yes" : "no") << "\r\n";
        text << "Play active: " << (gActive ? "yes" : "no") << "\r\n";
        text << "----------------------------------------\r\n";
        text << "Phase: " << gCrashStage.load(std::memory_order_relaxed) << "\r\n";
        if (record) {
            text << "Exception code: 0x" << std::hex << std::uppercase << record->ExceptionCode << "\r\n";
            if(record->ExceptionCode==0xE06D7363u)
                text << "Exception kind: unhandled Microsoft C++ exception (not an access violation)\r\n";
            text << "Fault address: 0x" << faultAddress << "\r\n";
            if (!faultModulePath.empty()) {
                text << "Fault module: " << narrowForCrashReport(faultModulePath) << "\r\n";
                text << "Module base: 0x" << moduleBase << "\r\n";
                text << "Module offset: 0x" << (faultAddress - moduleBase) << "\r\n";
            }
            if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
                const ULONG_PTR operation = record->ExceptionInformation[0];
                const ULONG_PTR address = record->ExceptionInformation[1];
                const char* operationName = operation == 0 ? "read" : (operation == 1 ? "write" : (operation == 8 ? "execute" : "unknown"));
                text << "Access violation: " << operationName << " at 0x" << address << "\r\n";
            }
        }
        text << std::dec;
        text << "Process ID: " << GetCurrentProcessId() << "\r\n";
        text << "Thread ID: " << GetCurrentThreadId() << "\r\n";
        if (exceptionPointers && exceptionPointers->ContextRecord) {
#ifdef _M_X64
            const CONTEXT* context = exceptionPointers->ContextRecord;
            text << std::hex << std::uppercase;
            text << "RIP: 0x" << context->Rip << "  RSP: 0x" << context->Rsp << "  RBP: 0x" << context->Rbp << "\r\n";
            text << "RAX: 0x" << context->Rax << "  RBX: 0x" << context->Rbx << "  RCX: 0x" << context->Rcx << "\r\n";
            text << "RDX: 0x" << context->Rdx << "  RSI: 0x" << context->Rsi << "  RDI: 0x" << context->Rdi << "\r\n";
            text << std::dec;
#endif
        }
        text << "\r\nA matching .dmp minidump is written beside this report when Windows DbgHelp is available.\r\n";
        text << "Please include both files when reporting a repeated crash.\r\n";
        const std::string bytes = text.str();
        DWORD written = 0;
        WriteFile(file, bytes.data(), DWORD(std::min<size_t>(bytes.size(), size_t((std::numeric_limits<DWORD>::max)()))), &written, nullptr);
        FlushFileBuffers(file);
        CloseHandle(file);
    }

    const DWORD dumpError = writeVcsMiniDump(dumpPath, exceptionPointers);
    {
        std::ofstream report{std::filesystem::path(textPath), std::ios::binary | std::ios::app};
        report << "Minidump result (0 = saved): " << dumpError << "\r\n";
    }

    const bool cppException=record&&record->ExceptionCode==0xE06D7363u;
    std::wstring message = std::wstring(cppException?
        L"reVCS stopped after an unhandled C++ exception.\r\n\r\n":
        L"reVCS stopped after an access violation or another fatal exception.\r\n\r\n") +
                           L"Crash report:\r\n" + textPath +
                           L"\r\n\r\n" + (dumpError == ERROR_SUCCESS ? L"Minidump saved:\r\n" : L"Minidump could not be saved:\r\n") + dumpPath +
                           L"\r\n\r\nIf the crash repeats, include both files. The module name and exact failing address are now recorded.";
    showVcsCatastrophicError(message);
    return EXCEPTION_EXECUTE_HANDLER;
}

int RunGame(HINSTANCE hInstance, int showCommand) {
    SetUnhandledExceptionFilter(GameExceptionFilter);
    gEmergencyMemory=VirtualAlloc(nullptr,1024u*1024u,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    try {
        gCrashStage.store("Initializing application", std::memory_order_relaxed);
        return StartGame(hInstance, showCommand);
    } catch (const std::bad_alloc&) {
        FatalMemoryError();
    } catch (const std::exception& exception) {
        writeVcsHandledCrash(exception.what());
        showVcsCatastrophicError(widen(exception.what()));
        return 1;
    } catch (...) {
        writeVcsHandledCrash("Unknown C++ exception");
        showVcsCatastrophicError(L"reVCS stopped because of an unexpected error.");
        return 1;
    }
}
