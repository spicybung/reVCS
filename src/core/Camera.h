// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/peds/PlayerPed.h"
#include "src/streaming/World.h"
#include "src/entities/Physical.h"
#include "IdleCamera.h"

struct CScriptWorld;
struct CVehicle;
struct CGame;
struct CRestartState;

struct CIdleCameraState {
    VcsIdleCamera::State controller;
    bool viewCaptured = false;
    bool followPed = false;
    float yaw = 0.0f, pitch = 0.0f, fieldOfView = 70.0f, distance = 3.5f;
    float safeDistance = 3.5f;
    CVector eyeOffset{}, targetOffset{}, stringEyeOffset{};
};

struct CSpeedCamera {
    CVector shake{};
    CVector aimShift{};
    uint8_t blur = 0, historyOpacity = 0;
    uint16_t shakePhase = 0;
};

struct CVehicleCameraInput {
    CCameraInput look{};
    bool lookBehind = false, lookLeft = false, lookRight = false;
    bool scriptedZoom = false;
    bool viceCityChase = false;
    int8_t firstPersonSeat = -1; // Zero is the driver, positive seats are passengers.
    float zoom = 0;
    // # The physical pool slot distinguishes ambient vehicles without script handles.
    int32_t vehicleSlot = -1;
};

struct CVehicleCameraState {
    bool initialized = false;
    int32_t model = -1, handle = -1, vehicleSlot = -1, lastMode = -1;
    float zoom = 0, betaSpeed = 0, alphaSpeed = 0, manualSeconds = 0, fieldOfView = 70;
    CVector historyFar{}, historyNear{}, lastPosition{};
    float lastHeading = 0;
    bool viceCityChase = false, viceCityRecentering = false, viceCityLookAside = false;
    float viceCityHeightAngle = 0, viceCityZoomAngle = 0;
    unsigned cinematicIndex = 0;
    int32_t cinematicMode = -1;
    float cinematicSeconds = 0;
    CVector cinematicEye{};
    bool followingWall = false;
    float wallElevation = 0, wallOrbit = 0, wallTilt = 0;
};

struct CCamera {
    CIdleCameraState idle;
    bool initialized = false, refocusing = false;
    float yaw = 0, pitch = 0, distance = 3.5f, requestedDistance = 3.5f;
    unsigned vehicleView = 1;
    int32_t vehicleMode = 2;
    bool vehicleCameraActive = false, firstPersonOnFoot = false, firstPersonVehicle = false;
    bool firstPersonBodyVisible() const {
        return firstPersonOnFoot || (vehicleCameraActive && firstPersonVehicle);
    }
    CVector vehicleUp{0, 0, 1};
    float vehicleNearClip = .9f;
    CVehicleCameraState vehicleController;
    bool aimLocked = false;
    bool deathCameraActive = false;
    CVector aimTarget{};
    // # Per-frame native lock-camera inputs supplied by the rendered player, decoded weapon and viewport. Missing inputs do not synthesize a pivot.
    CVector aimPlayerRoot{};
    bool aimPlayerRootValid = false;
    CVector aimTargetRoot{};
    bool aimTargetRootValid = false;
    int32_t aimNativeWeapon = -1, aimFireType = -1;
    float aspectRatio = 0;
    bool nativeLockActive = false, nativeFollowPedActive = false;
    float nativeLockFieldOfView = 70;
    CVector target, eye, stringEye;
    // # Runtime view only; persistent script intent lives in the mission world.
    bool manualAimActive = false, manualAimHit = false;
    bool freeAimActive = false;
    int32_t manualAimMode = 0;
    // # Vehicle cameras keep the native horizontal FOV. Projection/culling convert it once using the actual viewport aspect ratio.
    float fieldOfView = 70;
    CSpeedCamera speedEffects;
    CVector manualAimHitPoint{};
};

struct CManualAimInput {
    CCameraInput look{};
    CVector head{}, torso{}, shoulder{};
    bool headValid = false, torsoValid = false, shoulderValid = false;
    bool zoomIn = false, zoomOut = false, controlEnabled = true, suspended = false;
    bool cameraAiming = false, firstPerson = false;
    int32_t weaponMode = 0;
    int32_t nativeWeapon = -1;
    float weaponRange = 0;
};

int32_t WeaponManualAimMode(int32_t nativeWeapon);
bool PlayerSeatedDriveByVehicle(const CScriptWorld& environment, int32_t nativeWeapon,
                                std::array<float, 16>* matrix = nullptr);
CVector SeatedDriveByLocalTarget(const CScriptWorld& environment, const std::array<float, 16>& matrix,
                                 bool manualActive);
bool UpdateManualAimCamera(CCamera& camera, CScriptWorld& environment, const CVector& player, float heading,
                           const CManualAimInput& input, const CWorld& world);
bool FirstPersonAllowed(const CGame& runtime, const CScriptWorld& world);
CVector FirstPersonEye(const CGame& runtime, const CVector& player, float bodyHeading);
void UpdateFirstPersonCamera(CCamera& camera, const CGame& runtime, const CVector& player, float heading,
                             const CCameraInput& input, float seconds);
bool UpdateFreeAimCamera(CCamera& camera, const CVector& player, const CVector& anchor, float heading,
                         const CCameraInput& input, float seconds, float range, const CWorld& world,
                         const CVector* firstPersonEye = nullptr);
std::array<float, 3> SampleCameraShake(CScriptWorld& environment);
CSpeedCamera GetVehicleSpeedCamera(bool vcs, int vehicleType, float speed, bool eligible, uint32_t random);
void UpdateSpeedCamera(CCamera& camera, CScriptWorld& environment, bool vcs, int vehicleType, float speed,
                       bool eligible);
void UpdateStoriesSpeedCamera(CCamera& camera, CScriptWorld& environment, const CVehicle& vehicle,
                              const CTrafficActor& actor, float seconds, bool eligible, bool psp = false);
void ResetVehicleSpeedCamera(CCamera& camera);
void ApplySpeedCamera(CCamera& camera);
float AdvancedSprintCameraRoll(const CGame& runtime, const CCamera& camera, const CScriptWorld& environment);
void ApplyCameraShake(CCamera& camera, CScriptWorld& environment);
void ApplyScriptViewEffects(CCamera& camera, CScriptWorld& environment);
bool ShakeCameraAt(CScriptWorld& environment, const CVector& position, float strength);
bool CameraSphereVisible(const CCamera& camera, const CVector& point, float radius, float aspect,
                                  float nearClip, float farClip, const CVector& up = {0, 0, 1});
bool CameraScreenCoordinates(const CCamera& camera, const CVector& point, float aspect,
                                      std::array<float, 2>& screen, const CVector& up = {0, 0, 1});
void UpdateScriptCameraFocus(CScriptWorld& environment);
float ScriptCameraDistance(const CScriptWorld& environment, float base, bool vehicle);
int32_t CycleVehicleCameraMode(int32_t current, int direction = 1, int32_t model = -1);
bool UpdateVehicleCamera(CCamera& camera, const CVehicle& vehicle, const CTrafficActor& actor,
                         const CVehicleCameraInput& input, float seconds, const CWorld& world);

void ResetStoriesCamera(CCamera& camera, const CVector& player, float heading);
inline double DeathCameraNearClip(const CCamera& camera) {
    return std::clamp(double(camera.distance) * .22, .025, .22);
}
bool UpdatePlayerDeathCamera(CCamera& camera, CRestartState& restart, const CCamera& lastVisibleCamera,
                             const CGame& runtime, const CScriptWorld& environment, const CVector& player,
                             float heading, const CWorld& world);
void CancelIdleCamera(CCamera& camera, const CVector& player);
bool UpdateIdleCamera(CCamera& camera, const CGame& runtime, const CScriptWorld& environment,
                      const CVector& player, float heading, const CPadState& movement, const CCameraInput& look,
                      bool actionInput, bool interfaceAvailable, float seconds, const CWorld& world);
bool ResetStoriesCameraForTransition(CCamera& camera, const CVector& player, float heading, bool preserveAim);
void UpdateStoriesCamera(CCamera& camera, const CVector& player, float heading, const CCameraInput& input,
                         float seconds, const CWorld& world, bool collisionEnabled = true,
                         bool nativeFollowPed = false);
// # Returns the unobstructed fraction of the camera segment, with near-plane clearance.
float StoriesCameraVisibility(const CWorld& world, const CVector& target, const CVector& eye);

float TraceNativeSegment(const CWorld& world, const CVector& start, const CVector& end);
float TraceNativeModelSegment(const CColModel& model, const std::array<float, 16>& matrix, const CVector& start,
                              const CVector& end, bool psp = false);
// # Keep invisible collision barriers; callers must resolve visible script-object hits separately.
float TraceWeaponScenery(const CWorld& world, const CVector& start, const CVector& end, bool melee, bool sniper,
                         bool skipVisibleScriptObjects, uint32_t& hitInstance,
                         const std::array<int32_t, 4>* snowmen = nullptr);
float TraceNativeSegmentWithoutVisibleScriptObjects(const CWorld& world, const CVector& start,
                                                    const CVector& end);
float TraceMeleeScenery(const CWorld& world, const CVector& start, const CVector& end,
                        bool skipVisibleScriptObjects);
float TraceNativeSegmentCategories(const CWorld& world, const CVector& start, const CVector& end,
                                   bool buildings, bool dummies);
float TraceNativeSectorSegment(const CWorld& world, const CVector& start, const CVector& end,
                               uint16_t sectorLists);

float TraceNativeGround(const CWorld& world, const CVector& start, const CVector& end, uint8_t& surface,
                        CVector* normal = nullptr);
float TraceNativeVehicleGround(const CWorld& world, const CVector& start, const CVector& end, uint8_t& surface,
                               CVector* normal = nullptr);
float TraceNativeMapGround(const CWorld& world, const CVector& start, const CVector& end);
float TraceNativeMapGroundExcluding(const CWorld& world, const CVector& start, const CVector& end,
                                    uint32_t poolHeader, uint32_t poolIndex);
float TraceNativeTrafficSurface(const CWorld& world, const CVector& start, const CVector& end, uint8_t& surface,
                                CVector& normal);
float TraceNativeBuildingGround(const CWorld& world, const CVector& start, const CVector& end, CVector& normal);
float TraceNativeBuildings(const CWorld& world, const CVector& start, const CVector& end);
