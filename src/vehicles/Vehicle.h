// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/GameTypes.h"

struct CAmbientDriverAim {
    uint64_t identity = 0;
    bool valid = false;
    CVector root{}, head{}, torso{}, vehiclePosition{};
    float vehicleYaw = 0;
};

struct CServiceCrewState {
    int32_t model = -1;
    uint8_t seat = 0;
    float health = 100, armour = 0;
    template <class Archive> void saveState(Archive& archive) { archive(model, seat, health, armour); }
};

struct COriginalDrivingSettings {
    eDrivingProfile mode = eDrivingProfile::Original;
    bool active() const { return mode != eDrivingProfile::Original; }
    bool preserveTransmissionCadence = false;
    bool usesStoriesTransmissionCadence() const {
        return preserveTransmissionCadence || mode != eDrivingProfile::IV;
    }
    float compressionScale = 1, reboundScale = 1, antiRoll = 0;
    uint32_t modelId = UINT32_MAX, modelNameHash = 0;
    float mass = 0, turnMass = 0, maximumVelocity = 0, maximumTransmissionVelocity = 0, maximumAiVelocity = 0;
    float steeringLock = 0, runtimeTopSpeed = 0, runtimeSteering = 0;
    float drag = 0, engine = 0, inertia = 0, brake = 0, brakeBias = 0, traction = 0, tractionLoss = 0,
          tractionBias = 0;
    float suspensionForce = 0, suspensionDamping = 0, suspensionBias = 0, collisionDamage = 0;
    float runtimeTraction = 0, runtimeEngine = 0, runtimeBrake = 0, runtimeDrag = 0, runtimeTractionLoss = 0;
    float runtimeSuspensionForce = 0, runtimeSuspensionDamping = 0;
    uint8_t driveType = 0;
    std::array<float, 3> centerOfMass{};
    uint8_t gearCount = 0;
    std::array<CVehicleGear, 8> gears{};
};

enum class eVcsDriverThreat : uint8_t { Gunshot, Aim, Collision, Attack };
enum class eVcsDriverResponse : uint8_t { Calm, HeardThreat, DriveAway, LeaveCar };
struct CGame;
void ThreatenVcsDriver(CGame& runtime, size_t slot, eVcsDriverThreat cause);

struct CVehicle {
    eVcsDriverResponse driverResponse = eVcsDriverResponse::Calm;
    float driverThreatUntil = 0, driverExitRetryAt = 0;
    float driverEscapeCruise = 0;
    bool psychicControlled = false;
    uint64_t psychicIdentity = 0;
    CAmbientDriverAim driverAim;
    CScriptVehicleTravel scriptTravel;
    CVehiclePedSweepState pedestrianSweep;
    VcsTrafficSupport::RailState vcsTrafficRail;
    uint64_t ambientDriverSpeechIdentity = 0;
    size_t ambientDriverSpeechModel = SIZE_MAX;
    CVector driverSpeechPosition{};
    uint64_t serviceCrewIdentity = 0;
    int32_t pendingCrewModel = -1;
    uint8_t pendingCrewSeat = 0;
    float pendingCrewHealth = 100, pendingCrewArmour = 0;
    std::array<CServiceCrewState, 2> pendingAdditionalCrew{};
    // # Ambient service routes follow the vehicle when traffic slots move.
    std::shared_ptr<CServiceVehicleAutopilot> serviceAutopilot;
    uint64_t emergencyFireIdentity = 0;
    float emergencyFireStrength = 1.0f;
    bool explicitComponents = false;
    std::array<int32_t, 2> components{-1, -1};
    CForkliftState forklift;
    bool craneCarried = false;
    std::array<float, 16> craneFrame{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bool aiActive = false;
    int8_t drivingStyle = 0, aiMission = 0;
    bool fortBaxterResponder = false;
    bool helicopterObstacle = false;
    float helicopterFloor = 0, helicopterClearance = 0, helicopterAvoidance = 0;
    int32_t aiTargetVehicle = -1;
    uint32_t aiMissionStartedAt = 0;
    uint32_t lastNativeVehicleContactAt = 0, lastNativeTrafficMovementAt = 0;
    uint16_t routeSeed = 0, alarmMilliseconds = 0;
    bool avoidLevelTransitions = false, fastLane = true, lanePolicySet = false, convoy = false;
    uint8_t straightLineDistance = 0;
    float massMultiplier = 1, turnMassMultiplier = 1;
    std::array<uint8_t, 7> panelDamage{};
    std::array<uint8_t, 4> lightDamage{};
    float heliOrientation = -1, rotorSpeed = 0, rotorAngle = 0;
    uint32_t policeHeliAimSince = 0, policeHeliNextShot = 0, policeHeliLastClock = 0;
    bool policeHeliAiming = false;
    std::array<float, 3> vcsPlaneControlAxes{};
    std::array<float, 4> vcsJetSkiAxes{};
    revcs_vcs_jetski_pose::State vcsJetSkiPose;
    float vcsJetSkiBrake = 0;
    float vcsJetSkiContactImpulse = 0;
    uint32_t bikeLastCollisionAt = 0;
    bool bikeCollisionTimeValid = false;
    std::array<float, 3> vcsJetSkiContactNormal{};
    bool heliStabiliser = false, heliCrashing = false;
    int32_t lastCollidedSlot = -1;
    int32_t pendingContactSlot = -1;
    bool pendingBodyImpact = false;
    bool abandonedBody = false;
    VcsVehicleRest::State nativeRest;
    float roadContactDeltaSpeed = 0;
    bool hitStaticWallThisFrame = false;
    CVector bodyScrapePosition{}, bodyScrapeVelocity{};
    float bodyScrapeSpeed = 0, bodyScrapeTime = 0;
    bool bodyScraping = false;
    bool watertight = false, strong = false, upsideDownDamageDisabled = false;
    bool canBurstTyres = true, visiblyDamaged = false, boatAnchored = false;
    float tractionMultiplier = 1;
    std::array<uint8_t, 4> tyreStatus{};
    VcsVehicleTyres::State tyres;
    std::array<uint8_t, 6> doorDamage{};
    float bonnetOpenRatio = 0, bootOpenRatio = 0, bootAngularVelocity = 0;
    std::array<float, 3> angularVelocity{};
    int32_t colorSet = -1, scriptColorSet = -1;
    bool clumpVisible = true;
    bool positionFrozen = false, collisionEnabled = true, loadCollision = true;
    bool onlyDamagedByPlayer = false, canBeDamaged = true, visible = true, siren = false, wrecked = false;
    bool taxiLight = false, bikeStandingOverride = false;
    int32_t doorLock = 0;
    uint8_t renderAlpha = 255;
    bool trafficFadingIn = false;
    bool heavy = false;
    uint8_t damageProofs = 0;
    int32_t autoPilotMission = -1;
    bool missionDriver = false, engineOn = true;
    float boatAcceleratorInput = 0, boatBrakeInput = 0, boatSteeringInput = 0;
    float boatAnchorHeading = 10000.0f;
    float waterCannonYaw = 0, waterCannonPitch = .05f;
    CVehicleWaterState water;
    float speed = 0, health = 1000;
    CVehicleDefinition nativeDefinition;
    CVehicleTransmissionState transmission;
    bool nativeHandling = false;
    float yawVelocity = 0;
    std::array<float, 4> doorOpenRatios{};
    std::array<float, 4> wheelPositions{};
    std::array<float, 4> wheelSpringRatios{1, 1, 1, 1};
    std::array<bool, 4> wheelContacts{};
    std::array<bool, 4> wheelContactHistoryValid{};
    std::array<float, 4> wheelContactTimers{};
    std::array<CVector, 4> wheelContactPoints{}, wheelContactNormals{};
    std::array<uint8_t, 4> wheelSurfaces{};
    std::array<VcsVehicleContact::TyreState, 4> wheelTyreStates{};
    std::array<float, 4> wheelTyreSlip{};
    std::array<float, 4> ivContactSlip{};
    bool tyreForcesApplied = false;
    float bikeTyreAcceleration = 0;
    std::array<float, 3> bikeTyreAccelerationWorld{};
    float bikeLeanInput = 0;
    float bikeVisualLean = 0, bikeRawSteeringAngle = 0;
    bool bikeBeingPickedUp = false;
    std::array<float, 4> wheelLineFractions{1, 1, 1, 1};
    bool contactsValid = false, bodyContact = false;
    float stoppedSeconds = 0;
    size_t model = 0;
    bool waitingForSignal = false;
    bool parked = false;
    bool extendedGarageResident = false, retailGarageOverflow = false;
    struct ExitAnchor {
        CVector position{};
        float yaw = 0, suspension = 0, bodyPitch = 0, bodyRoll = 0, roadPitch = 0, roadRoll = 0,
              bikeVisualLean = 0;
        bool holdsRoadPose = false;
    };
    std::optional<ExitAnchor> playerExitAnchor;

    void capturePlayerExitAnchor(const CTrafficActor& actor, bool roadPose) {
        playerExitAnchor = ExitAnchor{actor.position, actor.yaw, suspension,     bodyPitch, bodyRoll,
                                      roadPitch,      roadRoll,  bikeVisualLean, roadPose};
    }

    bool hasRoadExitAnchor() const { return playerExitAnchor && playerExitAnchor->holdsRoadPose; }

    bool roadExitPoseAvailable(bool verifiedSupport = false) const {
        constexpr float degreesToRadians = .01745329251994329577f;
        const float up = std::cos((bodyRoll - roadRoll) * degreesToRadians) *
                         std::cos((bodyPitch + roadPitch) * degreesToRadians);
        return nativeDefinition.domain == eVehicleDomain::Road && (grounded || verifiedSupport) &&
               std::isfinite(up) && up > .55f && water.immersion <= 0 && !wrecked && health > 0 &&
               !positionFrozen && !craneCarried && !coopControlled && !psychicControlled &&
               !bikeBeingPickedUp && collisionEnabled;
    }

    bool roadExitAtRest(bool supportedAxles = false) const {
        constexpr float degreesToRadians = .01745329251994329577f;
        const float radius = std::hypot(halfWidth, halfLength);
        const float angularEdge =
            std::hypot(angularVelocity[0], angularVelocity[1], angularVelocity[2]) * radius;
        const float springEdge = std::hypot(springPitchVelocity, springRollVelocity) * radius;
        // # Three loaded tyres can hold a stopped chassis while its springs settle.
        const bool settling = supportedAxles && std::hypot(speed, lateralSpeed) <= .15f &&
                              std::fabs(chassisVerticalSpeed()) <= .35f;
        return std::hypot(speed, lateralSpeed) <= .5f && std::fabs(chassisVerticalSpeed()) <= .75f &&
               std::fabs(yawVelocity * degreesToRadians * radius) <= .75f && angularEdge <= .75f &&
               springEdge <= (settling ? 1.2f : .75f);
    }

    void releaseRoadExitAnchor() {
        if (!hasRoadExitAnchor())
            return;
        playerExitAnchor.reset();
        nativeRest = {};
    }

    void releaseRoadExitAnchorForMotion(CVector linear, CVector angular) {
        if (!hasRoadExitAnchor())
            return;
        const float radius = std::hypot(halfWidth, halfLength);
        if (std::hypot(linear.x, linear.y, linear.z) > .05f ||
            std::hypot(angular.x, angular.y, angular.z) * radius > .05f)
            releaseRoadExitAnchor();
    }

    bool roadExitAnchorDisplaced(const CTrafficActor& actor) const {
        if (!hasRoadExitAnchor())
            return false;
        const auto& anchor = *playerExitAnchor;
        return std::hypot(actor.position.x - anchor.position.x, actor.position.y - anchor.position.y,
                          actor.position.z - anchor.position.z) > .02f ||
               std::fabs(std::remainder(actor.yaw - anchor.yaw, 360.f)) > .25f ||
               std::fabs(std::remainder(bodyPitch - anchor.bodyPitch, 360.f)) > .25f ||
               std::fabs(std::remainder(bodyRoll - anchor.bodyRoll, 360.f)) > .25f ||
               std::fabs(std::remainder(roadPitch - anchor.roadPitch, 360.f)) > .25f ||
               std::fabs(std::remainder(roadRoll - anchor.roadRoll, 360.f)) > .25f ||
               std::fabs(suspension - anchor.suspension) > .02f;
    }

    void holdPlayerExitAnchor(CTrafficActor& actor) {
        if (!playerExitAnchor)
            return;
        const auto& anchor = *playerExitAnchor;
        actor.position.x = anchor.position.x;
        actor.position.y = anchor.position.y;
        speed = 0;
        lateralSpeed = 0;
        if (!anchor.holdsRoadPose)
            return;
        actor.position.z = anchor.position.z;
        actor.yaw = anchor.yaw;
        bodyPitch = anchor.bodyPitch;
        bodyRoll = anchor.bodyRoll;
        roadPitch = anchor.roadPitch;
        roadRoll = anchor.roadRoll;
        suspension = anchor.suspension;
        bikeVisualLean = anchor.bikeVisualLean;
        verticalSpeed = 0;
        suspensionVelocity = 0;
        nativeVerticalDrift = 0;
        yawVelocity = 0;
        angularVelocity = {};
        springPitchVelocity = 0;
        springRollVelocity = 0;
        wheelSpringImpulses = {};
        wheelDampingImpulses = {};
    }
    bool hasDriver = true;
    size_t driverModel = SIZE_MAX;
    eServiceRole serviceRole = eServiceRole::Civilian;
    bool vcsViceUnit = false;
    uint8_t vcsViceCrewSequence = 0;
    float vcsVicePlayerStopMilliseconds = 0;
    bool vcsViceExitRequested = false;
    bool policePursuing = false, playerBodyContact = false, infectedResponse = false;
    bool infectedPatrolResponse = false;
    float infectedPanicTime = 0;
    CVector infectedPanicSource{};
    float policeLastSeenAt = -100000.0f;
    VcsPoliceVehicle::Routine policeRoutine;
    int radioStation = -1;
    int initialRadioChannel = -1; // Native channel before the desktop station list is resolved.
    float displacedDriverTime = 0;
    CVector displacedDriverPosition{};
    float roadPitch = 0, roadRoll = 0, bodyHeight = 1.35f;
    float halfWidth = 0.8f, halfLength = 1.7f, mass = 1500, traction = 1, nextGroundCheck = 0;
    float handlingTopSpeed = 32, handlingReverse = 8, handlingEngine = 7, handlingBrake = 10;
    float handlingSteerLock = 35, handlingDrag = 1, handlingTractionLoss = 1;
    float handlingSuspensionForce = 1.4f, handlingSuspensionDamping = 0.4f;
    int primaryColor = -1, secondaryColor = -1, generator = -1, scriptHandle = -1, savedGarage = -1;
    uint32_t coopIdentity = 0;
    uint8_t garageOwner = 255;
    bool vcsGarageStorable = false;
    bool coopControlled = false, coopSeatReserved = false;
    float suspension = 0, suspensionVelocity = 0, bodyRoll = 0, bodyPitch = 0;
    float nativeVerticalDrift = 0; // Accepted XYZ drift awaiting the suspension force step.
    float springRollVelocity = 0, springPitchVelocity = 0, suspensionAnchorZ = 0;
    bool suspensionAnchorValid = false;
    std::array<float, 4> wheelSpringImpulses{}, wheelDampingImpulses{};
    float wheelRotation = 0, rearWheelRotation = 0, steeringAngle = 0, wheelRadius = 0.34f;
    float steeringInput = 0;
    bool steeringInputValid = false;
    // # Transient Game inspection state. These overrides are never saved.
    bool editorSpeedOverride = false, editorSteeringOverride = false;
    uint64_t editorInspectionIdentity = 0;
    float editorDesiredSpeed = 0, editorSteeringAngle = 0;
    float editorAiTargetSpeed = 0;
    bool editorAiTargetSpeedValid = false, editorSteeringSupported = false;
    bool editorTrafficAhead = false, editorPedestrianAhead = false;
    CVector wheelTravelPosition{};
    bool wheelTravelInitialized = false;
    bool braking = false, headlightsOn = false;
    float brakeLampPressure = -1.f;
    mutable CVehicleLampSignal lampSignal;
    bool burning = false;
    COriginalDrivingSettings originalDrivingSettings;
    bool charred = false;
    CRiderPaint riderPaint;
    float engineFireTime = 0;
    bool engineFireSpent = false; // Finite engine fuel stays spent until the damage is repaired.
    CVehicleFireSource fireSource;
    float delayedExplosionTime = -1;
    CVehicleFireSource delayedExplosionSource;
    bool handbrake = false;
    float longitudinalAcceleration = 0, particleTime = 0, engineFireParticleTime = 0, impactCooldown = 0;
    uint32_t particleFrame = 0;
    float throttle = 0, lateralSpeed = 0;
    float tyreSlip = 0, skidSmokeTime = 0;
    bool skidRoadContact = false;
    std::array<CVector, 4> skidContacts{};
    std::array<bool, 4> skidContactValid{};
    uint64_t roadSkidIdentity = 0;
    std::array<CBloodyTyreState, 4> bloodyTyres{};
    float verticalSpeed = 0;
    bool grounded = true;
    float chassisVerticalSpeed() const {
        return nativeDefinition.hasNativeSuspension && grounded ? suspensionVelocity : verticalSpeed;
    }
    struct RiderWall {
        CVector base{}, normal{};
        float speed = 0, travel = 0, roofZ = 0;
        bool active = false, cresting = false, returning = false;
    } riderWall;
    VcsStreetMods::Equipment streetMods;
    VcsGangHydraulics::State hydraulics;
};
inline constexpr int32_t VcsPoliceHelicopterHandle = -261;
inline constexpr int32_t VcsAmbientHelicopterHandle = -1000261;

inline bool ManagedHelicopter(const CVehicle& vehicle) {
    if (!vehicle.aiActive || vehicle.parked || vehicle.nativeDefinition.domain != eVehicleDomain::Air)
        return false;
    if (vehicle.scriptHandle == VcsPoliceHelicopterHandle)
        return vehicle.aiMission == 27 || vehicle.aiMission == 30;
    return vehicle.scriptHandle == VcsAmbientHelicopterHandle && vehicle.aiMission == 32;
}

inline float VcsJetSkiNativeAngularZ(const CVehicle& vehicle) {
    return (vehicle.yawVelocity * .01745329251994329577f + vehicle.angularVelocity[2]) * .02f;
}
void ApplyVehicleDefinition(CVehicle& vehicle, const CVehicleDefinition& definition);
const CIvHandlingRecord* SelectIvHandlingProfile(const CVehicleDefinition& definition, bool& exact);
void UpdateDrivingProfile(CVehicle& vehicle, eDrivingProfile mode);
