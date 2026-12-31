// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Pools.h"
#include "src/peds/Ped.h"
#include "src/vehicles/Vehicle.h"

bool VcsJetSkiRoomClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                        size_t target, const JetSkiRoomQuery& query, bool strongWaterContact);
bool VcsHelicopterRoomClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                            size_t target, const CVcsVehicleRoomQuery& query);
bool VcsDoorApproachClear(const CWorld& world, const CVector& from, const CVector& door, float originOffset);
bool VcsAutomobileRoomClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                            size_t target, const CVcsVehicleRoomQuery& query);
bool AutomobileRoomClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                         size_t target, const CVcsVehicleRoomQuery& query);
bool VehicleExitDoorReserved(const CGame& runtime, size_t target, unsigned nativeSeat, bool rightHandSide,
                             int32_t character = 0);
bool VehicleExitSeatOccupied(const CGame& runtime, size_t target, unsigned nativeSeat, int32_t character = 0);
bool VehicleExitPositionClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                              size_t target, const CVector& position, bool allowMotorcycleOverlap = false);
bool GroundAutomobileExit(const CWorld& world, float vehicleZ, CVector& landing);
bool VehicleExitDestinationClear(const CGame& runtime, const CWorld& world,
                                 const std::vector<CTrafficActor>& cars, size_t target,
                                 const CVector& position);
bool FindVehicleExitPosition(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                             size_t target, bool rightHandSide, const CVector& originalDoor, CVector& result);
void BindAmbientCharacterCallbacks(CGame& runtime, std::vector<CTrafficActor>& pedestrians);
bool CharacterTouchesVehicle(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                             int32_t character, int32_t vehicle);
bool ScriptLineOfSightHit(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                          const std::vector<CTrafficActor>& pedestrians, const CVector& start,
                          const CVector& end, uint32_t mask, int32_t ignoredCharacter = -1);
bool PhotographLineClear(const CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                         const std::vector<CTrafficActor>& pedestrians, int32_t character, const CVector& start,
                         const CVector& end);
bool PhotographVehicleLineClear(const CGame& runtime, const CWorld& world,
                                const std::vector<CTrafficActor>& cars,
                                const std::vector<CTrafficActor>& pedestrians, int32_t vehicle,
                                const CVector& start, const CVector& end);
bool PlayerCanCancelHijack(const CGame& runtime);
bool PlayerSeekingVehicle(const CGame& runtime, size_t target);
void CancelManualVehicleEntry(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& cars,
                              CVector& player);
enum class eSound {
    Footstep,
    Jump,
    Land,
    VehicleEnter,
    VehicleExit,
    Damage,
    WaterSplash,
    WeaponShot,
    WeaponReload,
    WeaponPickup,
    Melee,
    Explosion,
    VehicleImpact,
    VehicleStarter,
    RadioSwitch,
    VehicleAlarm,
    VehicleDoorOpen,
    VehicleDoorClose,
    MeleeSwing,
    VehicleTyrePop,
    VehicleTyreBump,
    DismembermentScream,
    InfectedVoice,
    GrappleScream,
    GrappleScreamStop,
    GrappleDeathGroan,
    PenanceFlame,
    PenanceVoice,
    Count
};
void UpdateGameVehicleDoor(CGame& runtime, size_t slot, const CVector& position, unsigned nativeSeat,
                           bool rightHandSide, eVehiclePhase phase, float seconds, bool quickJack = false);
constexpr size_t PlayTestSoundCount = size_t(eSound::Count);

enum class eInfectedVoiceCue : uint8_t { Roam, Lunge, Grab, Bite, Release, Turn, Pain };

struct CSoundEvent {
    eSound type;
    CVector position;
    int weapon = -1;
    int speaker = -1;
    uint64_t speakerIdentity = 0;
    int nativeSpeech = -1;
    int nativePedAudioEvent = -1;
    uint16_t nativeVoiceFirst = 0, nativeVoiceCount = 0;
    bool femaleVoice = false;
    uint8_t nativePedMoveState = 1;
    uint16_t severedVoiceModel = 0;
    eInfectedVoiceCue infectedVoice = eInfectedVoiceCue::Roam;
    int vehicle = -1;
    bool fatal = false;
    uint8_t surface = 0;
    bool meleeHitSolid = false;
    float volume = 1;
    float nativeTyreSuspensionChange = 0;
    bool nativeTyreFlatBump = false;
    bool positioned = false;
    bool severedHeadVoice = false, severedHeadCrack = false;
    float severedVoiceTime = 0;
    CSoundEvent(eSound value) : type(value) {}
};
struct CVehicleObstacle {
    CVector position;
    float yaw = 0, halfLength = 1.7f, halfWidth = 0.8f, height = 1.35f;
    bool collisionEnabled = true;
};
struct CCrouchWeaponPose {
    int32_t nativeWeapon = -1, animation = 155;
    uint32_t startedAt = 0, blendStartedAt = 0;
    float offset = 0, duration = 0;
    bool firstShotPending = false, hasFired = false, baseRestored = false;
    bool active() const { return animation == 215 || animation == 217; }
};
struct CMissionCombatState {
    VcsDismemberment::State dismemberment;
    VcsRagdoll::State ragdoll;
    bool bloodBurst = false, psychicControlled = false;
    CCorpseBloodState corpseBlood;
    CPlayerReactionPose pairedDeathPose;
    size_t weapon = 0;
    int32_t nativeWeapon = 0, magazine = 0;
    float cooldown = 0, reloading = 0;
    uint32_t shotSerial = 0;
    CCrouchWeaponPose crouchPose;
    bool extendedAutoCrouch = false;
    uint32_t extendedAutoCrouchDeadline = 0;
    CMeleeAttack melee;
    CPedContactState contact;
    VcsBulletReaction bulletReaction;
    CPedVehicleContactState vehicleContact;
    CCharacterWaterState water;
    CSnowFootstepState snowFootsteps;
    CVector muzzle{}, head{}, torso{};
    bool anchorsValid = false;
    bool muzzleValid = false;
    CVector nativeRoot{};
    bool nativeRootValid = false;
    float coughTime = 0;
    // # Transient physical state, shared with the character's water/body state.
    float verticalSpeed = 0;
    float airborneTime = 0, landingTime = 0;
    CVector gravityPosition{};
    bool gravityPositionValid = false, grounded = false;
    CVcsFallState fall;
    CRangedAttack ranged;
    bool standingGunAnimation = false;
    CVector poseTarget{};
    bool poseTargetValid = false;
};
struct CAdrenalineState {
    static constexpr int32_t pickupModel = 467;
    static constexpr uint32_t durationMilliseconds = 20000;
    bool enabled = false, active = false;
    uint32_t expiresAt = 0;
    int32_t pickupHandle = -1;
    template <class Archive> void saveState(Archive& archive) {
        archive(enabled, active, expiresAt, pickupHandle);
    }
};
struct CTargetIndicatorState {
    int32_t ambient = -1, handle = -1;
    uint8_t kind = 0;
    float healthRatio = 0;
    uint32_t frame = 0;
    bool active = false;

    void reset() { *this = {}; }
    void update(int32_t ambientTarget, uint8_t targetKind, int32_t targetHandle, float ratio,
                uint32_t nativeFrame) {
        ratio = std::isfinite(ratio) ? std::clamp(ratio, 0.0f, 1.0f) : 0.0f;
        if (!active || ambient != ambientTarget || kind != targetKind || handle != targetHandle ||
            nativeFrame < frame) {
            ambient = ambientTarget;
            kind = targetKind;
            handle = targetHandle;
            healthRatio = ratio;
            frame = nativeFrame;
            active = true;
        } else if (frame != nativeFrame) {
            if (ratio < healthRatio)
                healthRatio = std::max(0.0f, healthRatio - .1f);
            frame = nativeFrame;
        }
    }
};
struct CMissionCharacterDamage {
    int32_t handle = -1, model = -1;
    float amount = 0;
    bool playerAttack = false;
    uint8_t kind = 0;
    int32_t weapon = -1;
    uint8_t sourceKind = 0;
    int32_t sourceHandle = -1;
    bool headHit = false, critical = false;
    float attackTime = 0;
    uint8_t hitPiece = 0, hitDirection = 0;
};

struct CCoopPlayerHit {
    int32_t weapon = -1;
    int32_t explosionType = -1;
    uint32_t kind = 0, shot = 0, targetLife = 0;
    float attackTime = 0;
    CVector origin{}, impact{};
    uint8_t hitPiece = 0, hitDirection = 0;
};

struct CExtendedHaitianGang {
    static constexpr int32_t populationKind = 10;
    static constexpr int32_t pedestrianType = 32;
    bool available = false;
    std::array<int32_t, 2> pedModels{-1, -1};
    std::array<int32_t, 2> weapons{-1, -1};
    int32_t health = 100, armour = 0;
};

struct CInfectedDispatchState {
    unsigned level = 0;
    uint64_t identity = 0;
    CVector position{};
    float age = 0, carCooldown = 0, footCooldown = 0;
};

struct CGame {
    CInfectedDispatchState infectedDispatch;
    CVcsViceDispatchState infectedViceDispatch;
    CInfectedHorde infectedHorde;
    bool ragdollEnabled = false;
    ePsychicMode psychicMode = ePsychicMode::None;
    ePsychicAction psychicAction = ePsychicAction::Lift;
    CPsychicInput psychicInput;
    CPsychicState psychicState;
    uint64_t nextPsychicIdentity = 1;
    VcsRagdoll::State playerRagdoll, remoteRagdoll;
    CInfectedEncounter playerInfectedEncounter;
    float alexiaBurnSeconds = 0, alexiaCharredSeconds = 0, alexiaFireEmissionWait = 0;
    bool alexiaDeathScreamPlayed = false;
    bool infectedEncountersEnabled = false;
    CMissionHudCameraFade missionHudCameraFade;
    CCheatSettings cheats;
    CPlayRubbish rubbish;
    VcsAmbientPlanes::State ambientPlanes;
    uint64_t nextEmergencyIdentity = 1;
    bool extendedAndSaFeatures = false;
    bool extendedSaAdvanced = false;
    std::optional<bool> garageExtendedModeSeen;
    bool advancedSaAnimations() const { return extendedAndSaFeatures && extendedSaAdvanced; }
    VcsDismemberment::State playerDismemberment;
    VcsDismemberment::State remoteDismemberment;
    std::vector<VcsDismemberment::Fragment> detachedLimbs;
    std::vector<VcsDismemberment::HeadFragment> headFragments;
    uint32_t dismembermentRandom = 0x294A725Bu;
    uint64_t dismembermentAttack = 0, dismembermentSequence = 0;
    bool missionRoutesEnabled = false;
    bool firstPersonMode = false;
    float firstPersonFieldOfView = FirstPersonDefaultFov;
    bool radioCarouselEnabled = false;
    CRadioCarousel radioCarousel;
    bool aeroLowScreenDroplets = false;
    bool aeroUltraHighScreenDroplets = false;
    std::function<int32_t(const CVector&, int32_t)> extendedGangSlotAt;
    CExtendedHaitianGang extendedHaitianGang;
    CExtendedMovement extendedMovement;
    CPlayerTurn playerTurn;
    CTurnClips playerTurnClips;
    bool extendedTurnsAvailable = false;
    float playerReloadClipSeconds = 0.0f;
    float playerReloadElapsed = 0.0f;
    size_t playerReloadWeapon = SIZE_MAX;
    float playerCameraWaterDroplets = 0.0f;
    float playerCameraBloodDroplets = 0.0f;
    bool vehicleEffectsFirstPerson = false, vehicleEffectsLookingForward = true;
    bool viceCityChaseCamera = false;
    uint8_t nativeParticleLookDirection = 0;
    uint32_t playerCameraWaterSerial = 0;
    uint32_t playerCameraBloodSerial = 0;
    uint32_t playerCameraInfectedBloodSerial = 0, playerCameraLavaSerial = 0;
    float playerCameraInfectedBloodStrength = 0.0f, playerCameraLavaStrength = 0.0f;
    void recordCameraSurfaceSplash(float strength);
    CBoatScreenSpray boatScreenSpray;
    CScreenBloodView screenBloodView;
    CEscalatorState escalators;
    uint32_t playerVehicleAnnoyanceSerial = 0;
    CRestartTaxiState restartTaxi;
    uint32_t coopLife = 1;
    std::function<void(const CCoopPlayerHit&)> coopHitPlayer;
    bool coopGuest = false;
    bool coopConnected = false, coopFriendlyFire = false;
    // # Actual fitted game viewport, populated by the active renderer.
    uint32_t coopViewportWidth = 0, coopViewportHeight = 0;
    uint8_t coopPlayerIndex = 0;
    uint32_t coopDamageSerial = 0;
    int32_t coopRemoteVehicle = -1;
    std::function<bool(int32_t, int32_t, const CVector&)> coopVehicleEntryAllowed;
    std::function<int32_t(int32_t, const CVector&)> coopPreferredVehicleSeat;
    std::function<bool(uint32_t, const CVector&)> coopDisplaceDriver;
    bool coopRemoteAlive = false;
    uint32_t coopRemoteLife = 0;
    CVector coopRemotePosition{};
    CVector coopRemoteTorso{};
    float coopRemoteHeading = 0;
    std::function<int(const CVector&, bool)> coopChooseTarget;
    std::function<void(float, int32_t, uint8_t, int32_t, uint8_t)> coopDamageRemote;
    std::function<bool(const CMissionCharacterDamage&)> routeMissionCharacterDamage;
    struct CScriptWorld* missionEnvironment = nullptr;
    float nextPlayerVoiceTime = 0;
    bool playerCanSwim = true;
    bool playerSprintActive = false;
    VcsSprint::State playerSprint;
    bool vehicleBombButtonWasDown = false, vehicleTaxiButtonWasDown = false;
    CCharacterWaterState playerWater;
    bool playerDivingAvailable = false, playerDiveDown = false, playerDiveUp = false;
    float playerDiveEntryDuration = 0;
    std::function<float(float, float)> playerDiveRootDistance;
    bool vehicleExitRight = false, vehicleExitRear = false, vehicleWasParked = false;
    bool vehicleEntryDoorSelected = false, vehicleEntryScripted = false;
    bool vehicleJetSkiWaterContact = false, vehicleJetSkiHighAlign = false;
    std::string vehicleTransitionError;
    std::string vehiclePhysicsError;                 // Transient; never included in checkpoint state.
    std::set<uint64_t> vehicleContactPairsThisFrame; // Transient impulse bookkeeping; never saved.
    eVehicleEntryVariant vehicleEntryVariant = eVehicleEntryVariant::Normal;
    float vehicleApproachSpeed = 0, vehicleApproachMoveRatio = 0;
    float vehicleTransitionInitialRoll = 0, vehicleTransitionInitialPitch = 0;
    CVehicleExitPose vehicleExitPose;
    std::array<float, 2> vehicleBailoutHorizontalVelocity{};
    CVcsPedFallState playerJetSkiFall;
    bool playerJetSkiFallActive = false;
    std::function<CVector(int32_t, int32_t, float, float)> vehicleExitRootDelta;
    std::function<bool(const CGame&, const std::vector<CTrafficActor>&, CVector&)> sampleVehicleExitPosition;
    CPathFind livePaths;
    size_t appliedRoadChanges = 0;
    CPedStats playerStats;
    std::vector<CWeaponDefinition> weapons;
    std::vector<CWeaponInventory> inventory;
    std::vector<CWeaponInventory> confiscatedWeapons;
    std::array<CBetaWeaponGrant, size_t(eBetaWeapon::Count)> betaWeapons{};
    CAdrenalineState adrenaline;
    CKillFrenzy killFrenzy;
    bool betaVehicleBombsEnabled = false;
    uint64_t nextProjectileSequence = 1;
    CVector weaponBuybackPosition;
    bool weaponBuybackAvailable = false;
    bool busted = false;
    bool armyFatigues = true, fortBaxterAlarm = false;
    bool militaryScriptControlled = false, militaryScriptHostile = false;
    bool militaryPopulationEnabled = true;
    std::map<std::string, double> statistics;
    CVector statisticsPosition;
    bool statisticsPositionValid = false;
    uint8_t civilianSpawnsLeft = 0, infectedSpawnsLeft = 0;
    std::map<int32_t, uint32_t> modelsKilledByPlayer;
    unsigned fortBaxterKills = 0;
    uint32_t fortBaxterPendingDeaths = 0;
    bool fortBaxterWasInScriptZone = false, fortBaxterScriptStateObserved = false;
    float baxterDefenseScanAt = 0;
    uint32_t baxterDispatchCount = 0;
    float fortBaxterPopulationAt = 0, halloweenBaxterCivilianAt = 0;
    float fortBaxterHeat = 0, fortBaxterLastUpdate = 0;
    float policeDispatchTime = 0;
    float arrestProgress = 0;
    int arrestWanted = 0, arrestOfficer = -1;
    std::vector<CWeaponPickup> pickups;
    std::vector<CWeaponTrace> shotTraces;
    bool sniperTraceActive = false;
    CVector sniperTraceFrom{}, sniperTraceTo{};
    struct MovementInputSample {
        float horizontal = 0, forward = 0;
        bool analogMovement = false;
    };
    std::array<MovementInputSample, 10> drunkMovementHistory{};
    std::vector<CWeaponProjectile> projectiles;
    std::array<CVcsSniperBullet, 100> vcsSniperBullets{};
    std::array<CWaterCannon, 3> waterCannons{};
    std::vector<CParticle> particles;
    uint32_t particleRandomState = 180371;
    uint32_t particleEmitterFrame = 0;
    uint64_t particleEmitterListOrder = 0;
    float particleBumpGroundZ = 0, particleReferenceTicks = 0;
    bool particleBumpGroundValid = true;
    std::array<float, 2> particleViewportSize{640, 448};
    struct LandingPrint {
        CVector position{}, normal{0, 0, 1};
        float heading = 0, remaining = 0;
        bool left = false, blood = false;
    };
    std::vector<LandingPrint> landingPrints;
    CSnowFootprints snowFootprints;
    CSnowFootstepState playerSnowFootsteps;
    CAmbientParticleState ambientParticles;
    CHalloweenFlyEmitter halloweenFlies;
    VcsChimera::State chimera;
    bool chimeraModelReady = false;
    std::function<bool(int32_t, CNativeParticleDescriptor&)> readNativeParticleDescriptor;
    uint32_t bloodSplatSequence = 0;
    std::vector<CTyreBloodContact> tyreBloodContacts;
    std::vector<CEffect> effects, worldEffects;
    std::vector<CVector> vehiclePositions;
    std::vector<std::array<float, 16>> vehicleWorldMatrices;
    std::vector<CVehicleObstacle> movementCars;
    std::vector<CVector> movementPedestrians;
    CVector pedestrianContactPlayerVelocity{};
    float playerCoughTime = 0, aimPitch = 0;
    CVector playerMuzzle{};
    bool playerMuzzleValid = false;
    CVector playerHead{}, playerTorso{}, playerShoulder{};
    bool playerHeadValid = false, playerTorsoValid = false, playerShoulderValid = false;
    bool manualAimActive = false;
    int32_t manualAimMode = 0;
    CVector manualAimOrigin{}, manualAimTarget{};
    bool freeAimActive = false;
    CVector freeAimOrigin{}, freeAimTarget{};
    CFreeAimLock freeAimLock;
    CCrouchWeaponPose playerCrouchPose;
    std::map<int32_t, CMissionCombatState> missionCombat;
    CVector playerPosition{};
    size_t equippedWeapon = 0;
    int targetedPed = -1;
    uint64_t targetedDriverIdentity = 0, nextDriverAimIdentity = 1;
    bool targetLockRequested = false;
    bool playerAiming = false, playerAimTurning = false;
    size_t targetWeapon = SIZE_MAX;
    CVector targetPosition{};
    bool targetVisible = false;
    CTargetIndicatorState targetIndicator;
    float nextPickupRefresh = 0;
    bool weaponAi = true, pickupsEnabled = true;
    bool aggressivePedestrians = false;
    bool zombiePedestrians = false;
    bool waterIsLava = false;
    size_t zombiePedestrianModel = SIZE_MAX, zombiePedestrianWeapon = SIZE_MAX,
           tyrantPedestrianModel = SIZE_MAX;
    bool randomStreetWeapons = false;
    uint32_t combatRandom = 0x51A3D279u;
    uint32_t playerShotSerial = 0;
    uint8_t moonSize = VcsMoon::defaultSize;
    std::array<float, 3> moonAimDirection = VcsMoon::nativeAim;
    uint32_t photographSerial = 0;
    bool remoteDetonationHeld = false;
    float playerLastShotTime = -1000.0f;
    float playerLastGunshotTime = -1000.0f;
    CVector playerLastGunshotPosition{};
    CMeleeAttack playerMelee;
    uint8_t groundSurface = 0;
    float health = 100, armour = 0, verticalSpeed = 0;
    float playerDeathTime = 0;
    CCorpseBloodState playerCorpseBlood;
    CDeathAssociation playerDeath;
    CBulletReaction playerBulletReaction;
    CPedVehicleContactState playerVehicleContact;
    uint64_t nextVehiclePedContactIdentity = 1;
    // # The player can finish an exit association while still touching the source vehicle. Keep that pair separate until they no longer overlap.
    int32_t exitedVehicleSlot = -1;
    uint64_t exitedVehicleIdentity = 0;
    // # Continue gradual vehicle-pair separation after the exit association finishes, until the same vehicle no longer overlaps another vehicle.
    int32_t exitSeparationVehicleSlot = -1;
    uint64_t exitSeparationVehicleIdentity = 0;
    float gravity = GravityPerSecond;
    CVector windVelocity{};
    int money = 0, wanted = 0, occupiedVehicle = -1;
    CMoneyCounter moneyCounter;
    int32_t pendingBikeImpactVehicle = -1;
    CBikeFallDecision pendingBikeImpact;
    int32_t playerVehicleSeat = -1; // -1 driver; native passenger slots start at zero.
    int maxWanted = 6;
    CCrimeState crime;
    CRestartState playerRestart;
    CPlayerReactionState playerReaction;
    CPenance penance;
    bool pcCombatControls = false, pcGrabHeld = false, pcCancelAim = false;
    bool pcGrabCharge = false, pcGrabQuickStrike = false, pcGrabBodyStrike = false;
    bool equalizerScope = false, equalizerScopeHeld = false;
    int32_t combatControlWeapon = -1;
    CPlayerReactionBindings reactionBindings;
    uint64_t nextPatrolGroup = 1;
    float patrolRecruitAt = 0;
    bool policeIgnorePlayer = false;
    float wantedMultiplier = 1.0f;
    bool wastedActive = false;
    float respawnFade = 0;
    bool playerControl = true;
    bool pauseMenu = false, pauseOptions = false;
    bool pauseMap = false;
    float pauseMapZoom = 1.0f, pauseMapPanX = 0, pauseMapPanY = 0;
    int32_t mapCollectibleLayer = -1;
    CPauseMapWaypoint pauseMapWaypoint;
    CGpsRoute gpsRoute;
    bool radioEnabled = true;
    bool collisionOccupantDamage = false;
    std::vector<CRoadSkid> roadSkids;
    std::vector<CRoadSkidTrail> roadSkidTrails;
    CRiderTrails riderTrails;
    int skidFlameHeightCm = 0;
    uint64_t nextRoadSkidIdentity = 0;
    struct GeneratorState {
        bool spawned = false, waitingForDeparture = false;
        uint32_t nextSpawnAt = 0;
    };
    std::map<int32_t, GeneratorState> generatorStates;
    uint8_t carGeneratorPhase = 0;
    std::string radioStationStem, radioStationLabel;
    std::string splashScreen, lastScriptSplash;
    uint32_t lastSplashIsland = 0;
    bool suppressLevelSplash = false;
    float splashStartedAt = -100;
    float radioPopupTime = 0;
    std::vector<CEntryExit> entryExits;
    std::string entryError;
    float entryErrorUntil = 0;
    int visibleArea = 0, entryTransition = -1;
    float entryFade = 0, entryTime = 0, entryCooldown = 0;
    bool entryReverse = false, entryWarped = false, entryNeedsLeave = false, entryCameraResetPending = false;
    bool scriptTimeFrozen = false;
    bool debugClockFrozen = false;
    using VehicleAction = eVehicleAction;
    VehicleAction vehicleAction = VehicleAction::None;
    int transitionVehicle = -1;
    int pendingVehicleExit = -1;
    CVehicleEntryInput vehicleEntryInput;
    float vehicleActionTime = 0;
    float vehicleActionDuration = 0;
    CVector vehicleActionStart{}, vehicleActionDoor{};
    CVector vehicleApproachVehiclePosition{};
    float vehicleApproachVehicleHeading = 0;
    CVehiclePhaseTiming vehicleTiming;
    CVehiclePhaseSample vehiclePhase;
    std::vector<CVector> vehicleApproach;
    CVehicleApproachTimeline<CVector> vehicleApproachTimeline;
    bool vehicleTransitionPrepared = false;
    std::string missionText, missionHelp, pagerText;
    float clockHour = 12, gameMinutesPerSecond = 1;
    CClockProgress clockProgress;
    float elapsed = 0, footstepTime = 0, waterSplashCooldown = 0;
    uint32_t trafficClockMilliseconds = 0;
    uint32_t fallenWorldFrame = 0;
    bool fallenPlayerVehicleRepositioned = false;
    struct {
        CVector ground{}, lastProbe{};
        int area = 0;
        float nextProbe = 0;
        bool valid = false;
    } pspRecovery;
    double trafficClockRemainder = 0;
    bool trafficLightsForcedGreen = false;
    eDebugMovement debugMovement = eDebugMovement::Walking;
    float debugMoveSpeed = 10.0f;
    float movementSpeed = 0;
    std::array<float, 2> playerAnimationMoveDelta{};
    bool playerAnimationMoveDeltaValid = false;
    bool weightedMovement = false;
    float cornerLean = 0, cornerLead = 0;
    VcsMovement::SharpTurn sharpTurn;
    std::array<float, 2> weightedVelocity{};
    bool weightedStep = false;
    float playerGaitSpeedScale = 1.0f;
    float walkSpeed = 1.25f, runSpeed = 3.8f, sprintSpeed = 5.5f;
    float airborneTime = 0, landingTime = 0;
    float jumpLaunchDuration = 0, jumpLandingDuration = .35f, jumpLaunchTime = 0;
    CVcsFallState playerFall;
    float jumpRunBlend = -1, jumpSprintBlend = -1, playerMass = NativePedMass;
    float playerMoveBlend = 0, playerSprintBlend = 0;
    bool playerSprintFading = false;
    float playerLocomotionPhase = 0, playerStopTime = 0;
    int playerStopVariant = -1;
    std::array<float, 2> playerRunStopDuration{};
    std::function<float(unsigned, float, float)> playerRunStopDistance;
    std::function<float(bool, float, float)> playerCrouchRootDistance;
    std::function<float(eExtendedAction, float)> extendedClimbRootProgress;
    std::function<CVector(eExtendedAction, float, float)> extendedRollRootDelta;
    std::array<float, 2> jumpHorizontalVelocity{};
    bool jumpLaunching = false, jumpButtonHeld = false, jumpHorizontalValid = false, jumpFromLaunch = false;
    float pedestrianWalkSpeed = 1.25f, pedestrianRunSpeed = 3.8f;
    float nextVehicleRefresh = 0;
    float nextPedestrianRefresh = 0;
    float nextNearbyPopulationModelSearch = 0;
    uint32_t populationRandom = 0x4C435350u;
    uint32_t winterSlipRandom = 0x534E4F57u;
    std::vector<CPedStats> pedestrianModelStats;
    std::vector<eServiceRole> pedestrianModelRoles, modelServiceRoles;
    std::vector<std::string> modelNames;
    std::vector<std::array<uint32_t, 16>> pedestrianGroups;
    std::set<uint32_t> populationModelsAttempted;
    uint32_t vehicleRespawns = 0;
    std::vector<size_t> roadModels, waterModels;
    std::vector<CVehicleDefinition> modelDefinitions;
    std::vector<std::array<float, 3>> modelExtents;
    std::vector<float> modelWheelRadii;
    bool grounded = true, paused = false, hud = true, sounds = true;
    std::vector<CPed> pedestrians = std::vector<CPed>(Pools::Peds);
    std::vector<CVehicle> vehicles = std::vector<CVehicle>(Pools::Vehicles);
    size_t vehiclePoolOverride = 0;
    size_t trafficCapacity() const { return vehiclePoolOverride ? vehiclePoolOverride : Pools::Vehicles; }
    void reserveGarageVehicleSlots(size_t actorCount) {
        const size_t count = std::min(actorCount, vehicles.size());
        const size_t parked =
            size_t(std::count_if(vehicles.begin(), vehicles.begin() + count, [&](const auto& car) {
                return car.savedGarage >= 0 && (extendedAndSaFeatures || car.retailGarageOverflow);
            }));
        const size_t required = trafficCapacity() + parked;
        const size_t size = std::max(required, count);
        if (vehicles.size() != size)
            vehicles.resize(size);
    }
    std::vector<CSoundEvent> soundEvents;
    uint32_t policeHelicopterNextDispatch = 0;
    uint32_t ambientHelicopterLastDispatch = 0;
    VcsBlimp::State blimp;
    unsigned blimpBurstsPlayed = 0;
    std::optional<float> ordinaryJumpApexZ;
    bool buyBackWeapons();
    float maximumHealth() const;
    float maximumArmour() const;
    void reset(size_t pedModels, size_t vehicleModels, float hour);
    void damage(float amount, bool bleed = true, bool bypassArmour = false);
    bool riderVicActive() const { return penance.enabled && !coopGuest; }
    float sprintDrainScale() const { return riderVicActive() ? 2.f / 3.f : 1.f; }
    bool riderFireproof() const { return riderVicActive(); }
    bool ignoresRiderFireDamage(uint8_t kind, int32_t weapon) const {
        // # Molotov impacts arrive as explosions and direct flamethrower hits can arrive as shots.
        return riderFireproof() && (kind == 2 || weapon == 17 || weapon == 33);
    }
    bool inflictDamage(float amount, uint8_t kind, int32_t weapon, bool bleed = true, uint8_t piece = 0,
                       uint8_t direction = 0, bool playerAttack = false, const CVector* source = nullptr,
                       bool forceFatal = false, bool nonlethal = false);
    void recordCloseExecutionBlood(const CVector& victim, uint8_t kind, bool headHit, bool localPlayer,
                                   bool infected = false);
    CPedContactState playerPedContact;
    // # The rider borrows the native shotgun definition. Pickups, confiscation and saves continue to use the player's own inventory, even for that gun.
    struct RiderWeapon {
        size_t index = SIZE_MAX, previous = 0;
        CWeaponInventory rounds;
        static constexpr int capacity = 100;
        void rewardPenance() {
            if (index == SIZE_MAX || !rounds.owned)
                return;
            rounds.ammunition = std::min(capacity, rounds.ammunition + 5);
        }
    } riderWeapon;
    bool usingRiderWeapon() const {
        return riderWeapon.index != SIZE_MAX && equippedWeapon == riderWeapon.index;
    }
    size_t persistentWeapon() const {
        if (!usingRiderWeapon())
            return equippedWeapon;
        const auto previous = riderWeapon.previous;
        return previous < inventory.size() && inventory[previous].owned ? previous : 0;
    }
    CWeaponInventory& heldWeaponInventory() {
        return usingRiderWeapon() ? riderWeapon.rounds : inventory[equippedWeapon];
    }
    const CWeaponInventory& heldWeaponInventory() const {
        return usingRiderWeapon() ? riderWeapon.rounds : inventory[equippedWeapon];
    }
    CVector riderLandingOrigin{};
    float riderLandingStrength = 0;
    CVcsSwimSprint swimSprint;
    int driveBySide = 0;
    size_t lastDriveByWeapon = SIZE_MAX;
};
bool BeginPlayerDeath(CGame& runtime, CDeathAssociation association, bool force = false);
bool BeginBulletReaction(CGame& runtime, CBulletReaction& reaction, uint8_t direction,
                         const CBulletImpact& impact = {});
bool AdvanceBulletKnockdown(CGame& runtime, const CWorld& world, CBulletReaction& reaction, CVector& position,
                            float heading, float seconds, int32_t pedestrian = -1,
                            CCharacterWaterState* water = nullptr);
bool PlayerBulletReactionAllowed(const CGame& runtime);
bool PlayerBulletReactionActive(const CGame& runtime);
bool MissionBulletReactionAllowed(const CGame& runtime, int32_t handle);
bool MissionBulletReactionActive(const CGame& runtime, int32_t handle);
bool MissionBulletReactionOwnsMovement(const CGame& runtime, int32_t handle);
bool MissionMeleeOwnsMovement(const CGame& runtime, int32_t handle);
bool PlayerBulletReactionOwnsMovement(const CGame& runtime);
bool SetAdrenalineEnabled(CGame& runtime, bool enabled, bool vcs, std::string& error);
bool ActivateAdrenaline(CGame& runtime, bool vcs, std::string& error);
void ClearAdrenaline(CGame& runtime);
void UpdateAdrenaline(CGame& runtime);
uint32_t AdrenalineRemainingMilliseconds(const CGame& runtime);
float AdrenalineTimeScale(const CGame& runtime, float scriptTimeScale);
float AdrenalineAnimationRate(const CGame& runtime);
float VehicleTyreGrip(const CVehicle& vehicle);
void RecordVehiclePedestrianRecoil(CVehicle& vehicle, float nativeImpulse, const CVector& normal);
float CalcVehicleCollisionDamage(const CVehicle& vehicle, float damage, bool occupied);
bool PlaceParkedRoadVehicle(CVehicle& vehicle, CTrafficActor& actor, const CWorld& world);
bool PlaceVcsTrafficVehicle(CVehicle& vehicle, CTrafficActor& actor, const CWorld& world);
bool UpdateVcsTrafficSurface(CVehicle& vehicle, CTrafficActor& actor, const CWorld& world, uint32_t frame);
void UpdateScriptVehicleSystems(CGame& runtime, std::vector<CTrafficActor>& cars, float seconds);
void ApplyMissionVehicleOverrides(CVehicle& vehicle, CTrafficActor& actor, struct CScriptWorld& world,
                                  int32_t handle);
bool ChooseInitialVcsVehiclePaint(CGame& runtime, CVehicle& vehicle);
void InitializeVcsVehicleComponents(CVehicle& vehicle, struct CScriptWorld& world);
void BindVehicleAutopilotCallbacks(CGame& runtime, std::vector<CTrafficActor>& actors,
                                   const CWorld& nativeWorld);
void CaptureMissionVehicleOverrides(const CVehicle& vehicle, const CTrafficActor& actor,
                                    struct CScriptWorld& world, int32_t handle);
void StepVehicleScriptPhysics(CVehicle& vehicle, CTrafficActor& actor, float seconds);
bool BurstGameTyre(CGame& runtime, size_t slot, size_t wheel, bool applyForces);
bool HitGameTyre(CGame& runtime, size_t slot, size_t wheel, const CVector& point, const CVector& normal);
unsigned ApplySpikeStripTyres(CGame& runtime, const std::vector<CTrafficActor>& cars,
                              const std::array<CVector, 12>& segments);
int32_t FindAmbientVehicleNoSave(CGame& runtime, const std::vector<CTrafficActor>& actors,
                                 struct CScriptWorld& world, const std::array<float, 4>& bounds, int32_t model,
                                 bool aliveOnly);
void AdvanceGameClock(CGame& runtime, float hours);
void AdvanceGameClockSeconds(CGame& runtime, double seconds);
CPadState DelayedMovementInput(CGame& runtime, const CPadState& input, uint8_t delay);
bool SniperBulletInArea(const CGame& runtime, const std::array<float, 6>& bounds);
bool ConsumeRestartOverride(CScriptWorld& world, CVector& position, float& heading);
namespace VcsBaxterDefense {
void plan(CGame&, const CWorld*, std::vector<CTrafficActor>&, std::vector<CTrafficActor>&, const CVector&);
bool advance(CGame&, const CWorld&, size_t, CTrafficActor&, std::vector<CTrafficActor>&, float,
             const std::vector<CPedContactObstacle>&, const CVector&);
}
void UpdateGameTraffic(CGame& runtime, const CPathFind& paths, std::vector<CTrafficActor>& pedestrians,
                       std::vector<CTrafficActor>& cars, const CVector& player, float seconds,
                       const CWorld* world = nullptr);
bool GangPlayerProtected(const CGame& runtime, int32_t pedestrianType);
void UpdateMilitaryResponse(CGame& runtime, const CWorld* world, const CVector& player);
void CarryEscalatorActors(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& pedestrians,
                          CVector& player);
void UpdateFallenWorld(CGame& runtime, const CPathFind& paths, const CWorld& world,
                       std::vector<CTrafficActor>& pedestrians, std::vector<CTrafficActor>& cars);
bool RecoverFallenPlayer(CGame& runtime, const CWorld& world, CVector& player,
                         std::vector<CTrafficActor>& cars);
bool SafehouseProtectsParkedVehicle(const CGame& runtime, const CTrafficActor& actor, const CVehicle& vehicle);
void RefreshGameVehicles(CGame& runtime, const CPathFind& paths, std::vector<CTrafficActor>& cars,
                         const CVector& player, size_t maximum, const CWorld* world = nullptr,
                         std::vector<CTrafficActor>* pedestrians = nullptr);
size_t AmbientPedestrianTarget(const CGame& runtime, const CVector& point);
void RefreshPedestrians(CGame& runtime, const CPathFind& paths, const CWorld& world,
                           std::vector<CTrafficActor>& pedestrians, const CVector& player, float cameraYaw,
                           const std::vector<CTrafficActor>& cars);
void ExtinguishGameVehicle(CGame& runtime, size_t slot);
void UpdateGameVehicleEffects(CGame& runtime, const CTrafficActor& actor, CVehicle& vehicle, float seconds,
                              const CWorld* world = nullptr);
float ZonePopulationScale(const CScriptWorld& world, const CVector& point, bool vehicles);
inline float VcsPedFallPoseBlend(const CVcsPedFallState& fall, bool alive) {
    if (fall.recovering)
        return 1000;
    return !alive && fall.fallAnimation == 121 && fall.getUpAfter == UINT32_MAX ? 4.0f : 8.0f;
}

void UpdateVcsJetSkiOccupants(CGame& runtime, std::vector<CTrafficActor>& vehicles, CVector& player,
                              float& heading, float seconds);
void ResetPlayerSprint(CGame& runtime);
void UpdateGamePlayer(CGame& runtime, const CWorld& world, CVector& player, float& heading, float cameraYaw,
                      const CPadState& input, bool jump, bool interact, std::vector<CTrafficActor>& cars,
                      float seconds);

CNativeMoveResult MoveGameCharacter(const CWorld& world, const CGame& runtime, const CVector& from,
                                    const CVector& desired, int pedestrian = -1, bool avoidPlayer = false,
                                    bool followGround = true, bool collideWithPedestrians = true,
                                    int ignoredVehicle = -1);

CNativeMoveResult MoveGameCharacter(const CWorld& world, const CGame& runtime, const CVector& from,
                                    const CVector& desired, int pedestrian, bool avoidPlayer, bool followGround,
                                    bool collideWithPedestrians, int ignoredVehicle, int ignoredMissionPed);

bool MoveMissionPedestrian(CGame& runtime, const CWorld& world, int32_t handle,
                           const std::array<float, 3>& desired, std::array<float, 3>& result);

std::vector<CPedContactObstacle> PedContactObstacles(const CGame& runtime, const CWorld* world = nullptr);
CNativeMoveResult MoveAmbientPedestrian(CGame& runtime, const CWorld& world, size_t index, const CVector& from,
                                        const CVector& desired, float heading, float seconds,
                                        const std::vector<CPedContactObstacle>& obstacles,
                                        const CPedContactGoal* goal = nullptr);

int RemoteVehicleSlot(const CGame& runtime);
int VcsRemoteVehicleSlot(const CGame& runtime);
bool DetonateRemoteVehicle(CGame& runtime, bool contact = false);

int DispatchFootPolice(CGame& runtime, const CWorld& world, const CPathFind& paths,
                       std::vector<CTrafficActor>& actors, const CPed& officer, const CVector& player,
                       float cameraYaw, float seconds);

int PopulateFortBaxter(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& actors,
                       const CPed& soldier, const CVector& player, float cameraYaw = 0);
void UpdatePlayerVehicleStunts(CGame& runtime, const std::vector<CTrafficActor>& vehicles);
bool FindDeadCharacterPickupPosition(CGame& runtime, const CWorld& world,
                                     const std::vector<CTrafficActor>& cars, int32_t handle,
                                     std::array<float, 3>& result);

void UpdateVehicleWheelContactPose(CVehicle& vehicle, const CTrafficActor& actor);

inline void UpdateVehicleWheelTravel(CVehicle& vehicle, const CTrafficActor& actor, float seconds) {
    if (std::isfinite(seconds) && seconds > 0)
        vehicle.scriptTravel.finish({actor.position.x, actor.position.y, actor.position.z});
    const auto previous = vehicle.wheelTravelPosition;
    vehicle.wheelTravelPosition = actor.position;
    const bool initialized = vehicle.wheelTravelInitialized;
    vehicle.wheelTravelInitialized = true;
    if (!initialized || seconds <= 0 || actor.water || vehicle.craneCarried)
        return;
    const float dx = actor.position.x - previous.x, dy = actor.position.y - previous.y;
    const float travel = std::hypot(dx, dy);
    if (!std::isfinite(travel) || travel > std::max(5.0f, std::fabs(vehicle.speed) * seconds * 2.0f + 1.0f))
        return;
    const float heading = actor.yaw * 0.0174532925199433f;
    float rolling = dx * std::cos(heading) + dy * std::sin(heading);
    if (vehicle.riderWall.active) {
        const float dz = actor.position.z - previous.z;
        if (!std::isfinite(dz) ||
            std::abs(dz) > std::max(5.f, std::abs(vehicle.riderWall.speed) * seconds * 2.f + 1.f))
            return;
        const float pitch = vehicle.bodyPitch * .0174532925199433f;
        rolling = rolling * std::cos(pitch) + dz * std::sin(pitch);
    }
    const auto axleLocked = [&](bool front) {
        if (!vehicle.tyreForcesApplied || !vehicle.contactsValid)
            return false;
        const auto& wheels = vehicle.nativeDefinition.wheels;
        if (wheels.empty())
            return false;
        unsigned contacts = 0, locked = 0;
        for (size_t index = 0; index < wheels.size() && index < vehicle.wheelTyreStates.size(); ++index) {
            if (wheels[index].front != front)
                continue;
            const size_t line = vehicle.nativeDefinition.twoWheels() ? index * 2 : index;
            const bool inContact = vehicle.wheelContacts[line] ||
                                   (vehicle.nativeDefinition.twoWheels() && vehicle.wheelContacts[line + 1]);
            if (!inContact)
                continue;
            ++contacts;
            if (vehicle.wheelTyreStates[index] == VcsVehicleContact::TyreState::Locked)
                ++locked;
        }
        return contacts > 0 && locked == contacts;
    };
    const auto axleSupported = [&](bool front) {
        if (!vehicle.nativeDefinition.hasNativeSuspension || !vehicle.contactsValid)
            return vehicle.grounded;
        const auto& wheels = vehicle.nativeDefinition.wheels;
        for (size_t index = 0; index < wheels.size() && index < vehicle.wheelTyreStates.size(); ++index) {
            if (wheels[index].front != front)
                continue;
            const size_t line = vehicle.nativeDefinition.twoWheels() ? index * 2 : index;
            if (vehicle.wheelContacts[line] ||
                (vehicle.nativeDefinition.twoWheels() && vehicle.wheelContacts[line + 1]))
                return true;
        }
        return false;
    };
    if (axleSupported(true) && !axleLocked(true))
        vehicle.wheelRotation = AdvanceWheelRotation(vehicle.wheelRotation, rolling, vehicle.wheelRadius, 1.0f);
    if (axleSupported(false) && !vehicle.handbrake && !axleLocked(false))
        vehicle.rearWheelRotation =
            AdvanceWheelRotation(vehicle.rearWheelRotation, rolling,
                                 vehicle.nativeDefinition.wheelRadius(true, vehicle.wheelRadius), 1.0f);
    // # The wall solver places both hubs, even when they are on different surfaces.
    if (!vehicle.riderWall.active)
        UpdateVehicleWheelContactPose(vehicle, actor);
}

void UpdateAmbientPatrols(CGame& runtime, const CWorld* world, const std::vector<CTrafficActor>& actors);
