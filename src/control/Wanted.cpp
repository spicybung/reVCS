// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/debug/FrameTrace.h"
#include "PoliceDispatch.h"
#include "Wanted.h"
#include "ServiceCrew.h"
#include "src/core/VCSWorldCheats.h"
#include "PoliceResponse.h"
#include "src/core/HostQueries.h"
#include "RunningScript.h"
#include "src/core/Game.h"
#include "src/peds/ServicePopulation.h"
#include "src/peds/NativeNpcAim.h"
#include "src/core/NativeRandom.h"
#include "PoliceTracking.h"
#include <cmath>

namespace {
bool selectPoliceWeapon(const CGame& runtime, CPed& officer, int32_t nativeWeapon) {
    for (size_t index = 0; index < runtime.weapons.size(); ++index) {
        const auto& weapon = runtime.weapons[index];
        if (weapon.nativeId != nativeWeapon)
            continue;
        if (officer.weapon == index)
            return true;
        if (officer.weapon != index) {
            officer.weapon = index;
            officer.melee = {};
            officer.ranged = {};
            officer.lawTask = {};
            officer.fireFlash = 0;
            officer.reloading = 0;
            officer.weaponMuzzleValid = false;
        }
        officer.magazine = weapon.clipSize;
        officer.ammunition = 1000;
        return true;
    }
    return false;
}

bool playerOnVehicleSurface(const CGame& runtime) {
    if (!runtime.grounded || runtime.occupiedVehicle >= 0)
        return false;
    for (const auto& car : runtime.movementCars) {
        if (!car.collisionEnabled || std::fabs(runtime.playerPosition.z - car.position.z - car.height) > .2f)
            continue;
        const float angle = car.yaw * .01745329252f;
        const float cosine = std::cos(angle), sine = std::sin(angle);
        const float dx = runtime.playerPosition.x - car.position.x,
                    dy = runtime.playerPosition.y - car.position.y;
        if (std::fabs(dx * cosine + dy * sine) <= car.halfLength &&
            std::fabs(-dx * sine + dy * cosine) <= car.halfWidth)
            return true;
    }
    return false;
}

bool playerCarAlarmActive(const CGame& runtime) {
    if (runtime.occupiedVehicle < 0 || size_t(runtime.occupiedVehicle) >= runtime.vehicles.size())
        return false;
    const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
    return vehicle.nativeDefinition.nativeType == 0 && vehicle.health > 0 && !vehicle.wrecked &&
           vehicle.alarmMilliseconds != 0 && vehicle.alarmMilliseconds != UINT16_MAX;
}
}

CVector PoliceInstantHitEnd(CGame& runtime, const CPed& officer, const CVector& origin, const CVector& target,
                            float range, bool playerTarget, float spreadScale) {
    float targetSpeed = 0;
    if (playerTarget) {
        if (runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size()) {
            const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
            targetSpeed = std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed);
        } else {
            const float vertical =
                runtime.playerWater.active ? runtime.playerWater.verticalSpeed : runtime.verticalSpeed;
            targetSpeed = std::hypot(runtime.movementSpeed, vertical);
        }
    }
    return NativeNpcInstantHitEnd(origin, target, range, PoliceWeaponAccuracy(officer.serviceRole),
                                  playerTarget, targetSpeed / NativePhysicsRate, spreadScale,
                                  [&]() { return NativeRandomUnit(runtime.combatRandom); });
}

bool PoliceIgnorePlayer(const CGame& runtime) {
    return runtime.policeIgnorePlayer ||
           (runtime.missionEnvironment && runtime.missionEnvironment->everyoneIgnoresPlayer);
}

bool PoliceOfficerInControl(const CGame& runtime, const CPed& officer) {
    return std::isfinite(runtime.elapsed) && officer.health > 0 && officer.renderAlpha > 0 &&
           officer.state != ePedState::Dead && !officer.water.active &&
           !officer.ragdoll.active &&
           !(officer.ragdoll.requested && !officer.ragdoll.failed) &&
           !officer.bulletReaction.knockdown && !officer.bulletReaction.active(runtime.elapsed) &&
           officer.coughTime <= 0;
}

bool PoliceReloadPose(const CPed& officer) {
    return officer.health > 0 && officer.state == ePedState::Combat && !officer.water.active &&
           !officer.fleeActive && !officer.threatWaiting && officer.coughTime <= 0 &&
           !officer.bulletReaction.knockdown && officer.combatSpeed <= .12f &&
           (officer.reloading > 0 || (officer.ranged.active && officer.ranged.reloading));
}

bool PoliceLineOfSight(const CGame& runtime, const CWorld& world, const CVector& origin, const CVector& target,
                       int ignoredVehicle, int targetVehicle) {
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) ||
        !std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z))
        return false;
    float nearest = TraceNativeSegment(world, origin, target);
    if (nearest < .995f)
        return false;
    CVector normal{};
    for (size_t slot = 0; slot < runtime.vehicles.size(); ++slot) {
        const auto& vehicle = runtime.vehicles[slot];
        if (int(slot) == ignoredVehicle || int(slot) == targetVehicle || !vehicle.collisionEnabled ||
            !vehicle.nativeDefinition.collision)
            continue;
        std::array<float, 16> matrix{};
        if (slot < runtime.vehicleWorldMatrices.size())
            matrix = runtime.vehicleWorldMatrices[slot];
        else if (!runtime.missionEnvironment || !runtime.missionEnvironment->vehicleWorldMatrix ||
                 !runtime.missionEnvironment->vehicleWorldMatrix(vehicle.scriptHandle, matrix))
            continue;
        if (TraceCollisionModel(*vehicle.nativeDefinition.collision, matrix, origin, target, nearest, normal) &&
            nearest < .995f)
            return false;
    }
    return true;
}

bool PoliceOfficerCanArrest(const CGame& runtime, size_t officerIndex) {
    if (officerIndex >= runtime.pedestrians.size())
        return false;
    const auto& officer = runtime.pedestrians[officerIndex];
    return !PoliceIgnorePlayer(runtime) && PoliceOfficerInControl(runtime, officer) &&
           officer.isPolice(runtime.crime.vcs) && officer.policePursuing && officer.scriptHandle < 0 &&
           !officer.serviceVehicleIdentity && !officer.fortBaxterSoldier && !officer.fleeActive &&
           !officer.threatWaiting && !officer.melee.active && !officer.ranged.active && !officer.lawCombatAim &&
           officer.fireFlash <= 0 &&
           !PlayerReactionHoldsTarget(runtime.playerReaction, eReactionTargetKind::Ambient,
                                      int32_t(officerIndex), officer.stats.modelId);
}

void InitializePoliceLoadout(const CGame& runtime, CPed& officer) {
    if (!officer.isPolice(runtime.crime.vcs) || officer.scriptHandle >= 0 || officer.fortBaxterSoldier)
        return;
    const auto role = officer.serviceRole;
    const bool tactical = role == eServiceRole::Swat || role == eServiceRole::Vice;
    const bool federal = role == eServiceRole::Fbi || role == eServiceRole::Army;
    const int32_t nativeWeapon = tactical  ? (25)
                                 : federal ? (27)
                                           : 0;
    officer.armour = role == eServiceRole::Swat ? 50.0f : federal || role == eServiceRole::Vice ? 100.0f : 0.0f;
    selectPoliceWeapon(runtime, officer, nativeWeapon);
}

void ChoosePolicePursuitWeapon(const CGame& runtime, CPed& officer) {
    if (!officer.policePursuing || !PoliceOfficerInControl(runtime, officer) ||
        officer.weapon >= runtime.weapons.size() || runtime.weapons[officer.weapon].nativeId != 0)
        return;
    // # CopAI changes an unarmed cop's selection; it does not demote an issued gun.
    if (runtime.wanted > 1)
        selectPoliceWeapon(runtime, officer, 19);
    else if (runtime.wanted == 1 && !playerOnVehicleSurface(runtime))
        selectPoliceWeapon(runtime, officer, 4);
}

namespace {
void requestPoliceCrewExit(CGame& runtime, CVehicle& vehicle) {
    vehicle.policeRoutine.leaveRequested = true;
    if (!vehicle.serviceCrewIdentity)
        return;
    float delay = .1f;
    for (unsigned seat = 0; seat < 3; ++seat)
        for (auto& ped : runtime.pedestrians) {
            if (ped.serviceVehicleIdentity != vehicle.serviceCrewIdentity || ped.servicePassengerSeat != seat)
                continue;
            ped.policeLeaveVehicleAt = runtime.elapsed + delay;
            const uint32_t random = runtime.missionEnvironment
                                        ? runtime.missionEnvironment->nextNativeRandom()
                                        : VcsNativeRandom(runtime.populationRandom);
            delay += float(200u + random % 200u) / 1000.0f;
        }
}

void cancelPoliceCrewDeparture(CGame& runtime, CVehicle& vehicle) {
    vehicle.policeRoutine.leaveRequested = false;
    if (vehicle.serviceCrewIdentity)
        for (auto& ped : runtime.pedestrians)
            if (ped.serviceVehicleIdentity == vehicle.serviceCrewIdentity)
                ped.policeLeaveVehicleAt = -1;
}

}

void UpdatePoliceVehicleRoutine(CGame& runtime, const CWorld* world, const std::vector<CTrafficActor>& cars,
                                std::vector<CTrafficActor>& pedestrians, size_t index, const CVector& player,
                                float seconds, bool controlled) {
    if (index >= cars.size() || index >= runtime.vehicles.size() || !std::isfinite(seconds) || seconds <= 0)
        return;
    auto& vehicle = runtime.vehicles[index];
    auto& routine = vehicle.policeRoutine;
    const auto role = VehicleServiceRole(runtime, vehicle);
    const bool lawVehicle = LawEnforcementRole(role);
    const bool ambient = lawVehicle && !controlled && vehicle.scriptHandle < 0 && !vehicle.missionDriver &&
                         !vehicle.coopControlled && !vehicle.coopSeatReserved && vehicle.hasDriver &&
                         vehicle.health > 0 && !vehicle.wrecked && vehicle.visible && vehicle.clumpVisible &&
                         vehicle.renderAlpha > 0;
    const auto& actor = cars[index];
    if (ambient && !routine.crewGenerated && runtime.missionEnvironment && vehicle.pendingCrewModel < 0 &&
        std::none_of(
            vehicle.pendingAdditionalCrew.begin(), vehicle.pendingAdditionalCrew.end(),
            [](const auto& crew) { return crew.model >= 0; })) {
        vehicle.serviceRole = role;
        const size_t model = VehicleDriverModel(runtime, vehicle);
        const unsigned count = VcsPoliceVehicle::passengers(
            runtime.crime.vcs, vehicle.nativeDefinition.modelId, role, runtime.wanted,
            vehicle.nativeDefinition.twoWheels(), actor.water);
        bool complete = true;
        for (unsigned seat = 0; seat < count; ++seat) {
            if (VcsServiceSeatOccupied(runtime, vehicle, int32_t(seat)))
                continue;
            if (CreateVcsAmbientPassenger(runtime, pedestrians, cars, index, model, uint8_t(seat)) < 0) {
                complete = false;
                break;
            }
        }
        routine.crewGenerated = complete;
    }
    const bool wasPursuing = vehicle.policePursuing;
    const bool canRespond =
        ambient && VcsPoliceDispatch::mayPursue(
                       runtime.wanted, PoliceIgnorePlayer(runtime), runtime.playerControl, runtime.busted,
                       runtime.wastedActive, runtime.health, runtime.visibleArea);
    const float playerRange =
        std::hypot(actor.position.x - player.x, actor.position.y - player.y, actor.position.z - player.z);
    const float sightDistance = VcsPoliceResponse::VehicleSightDistance;
    const float dispatchDistance = VcsPoliceResponse::VehicleDispatchDistance;
    routine.targetVisible =
        canRespond && world && playerRange < sightDistance &&
        PoliceLineOfSight(runtime, *world, {actor.position.x, actor.position.y, actor.position.z + 1.2f},
                          {player.x, player.y, player.z + 1.2f}, int(index), runtime.occupiedVehicle);
    const bool notified = canRespond && !wasPursuing && playerRange < dispatchDistance;
    if (routine.targetVisible || notified) {
        routine.target.select(ePoliceTargetKind::Player, 1);
        routine.target.observe(player, runtime.elapsed);
        vehicle.policeLastSeenAt = runtime.elapsed;
    }
    const float rememberedRange =
        PoliceObservedDistance(actor.position, routine.target.position, routine.target.valid);
    const bool remembered = VcsPoliceResponse::continueVehicle(rememberedRange, runtime.elapsed,
                                                                              vehicle.policeLastSeenAt);
    vehicle.policePursuing = canRespond && (routine.targetVisible || notified || (wasPursuing && remembered));
    if (!vehicle.policePursuing) {
        if (wasPursuing && !controlled)
            vehicle.siren = false;
        if (vehicle.hasDriver) {
            routine.target = {};
            routine.mission = VcsPoliceVehicle::Mission::Cruise;
            routine.cruiseSpeed = 0;
            routine.stoppedCounter = 0;
            routine.stoppedCounterFraction = 0;
            routine.leaveRequested = false;
            vehicle.vcsViceExitRequested = false;
        }
        return;
    }
    if (!wasPursuing) {
        const uint32_t random = runtime.missionEnvironment ? runtime.missionEnvironment->nextNativeRandom()
                                                           : VcsNativeRandom(runtime.populationRandom);
        routine.mission = VcsPoliceVehicle::chooseMission(runtime.crime.vcs, runtime.wanted, random);
        routine.leaveRequested = false;
    }
    const bool targetDriving =
        runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size();
    const CVehicle* target = targetDriving ? &runtime.vehicles[size_t(runtime.occupiedVehicle)] : nullptr;
    const float targetSpeed = target ? std::hypot(target->speed, target->lateralSpeed, target->verticalSpeed) /
                                           VehicleStepsPerSecond
                                     : std::hypot(runtime.pedestrianContactPlayerVelocity.x,
                                                  runtime.pedestrianContactPlayerVelocity.y,
                                                  runtime.pedestrianContactPlayerVelocity.z) /
                                           VehicleStepsPerSecond;
    const float planarDistance =
        std::hypot(actor.position.x - routine.target.position.x, actor.position.y - routine.target.position.y);
    const bool avoidRamming = vehicle.nativeDefinition.modelId == 191;
    const float closePursuitDistance = vehicle.straightLineDistance > 0 ? float(vehicle.straightLineDistance)
                                       : VcsPoliceResponse::DirectInterceptDistance;
    routine.mission = VcsPoliceVehicle::updateMission(routine.mission, planarDistance,
                                                            closePursuitDistance, avoidRamming);
    const float handlingVelocity = vehicle.nativeDefinition.maximumAiVelocity;
    int cruise = VcsPoliceVehicle::wantedCruise(runtime.crime.vcs, runtime.wanted, handlingVelocity, 0,
                                                      world && world->nativePsp);
    if (VcsPoliceVehicle::closeMission(routine.mission))
        cruise = VcsPoliceVehicle::mellowCruise(cruise, runtime.wanted, targetDriving, rememberedRange,
                                                      targetSpeed);
    routine.cruiseSpeed = float(cruise) * VehicleStepsPerSecond / 60.0f;
    if (routine.targetVisible && targetDriving && VcsPoliceVehicle::closeMission(routine.mission) &&
        targetSpeed < VcsPoliceVehicle::stopSpeed(routine.mission))
        VcsPoliceVehicle::advanceStoppedCounter(routine, seconds * VehicleStepsPerSecond,
                                                      world && world->nativePsp, runtime.crime.vcs);
    else {
        routine.stoppedCounter = 0;
        routine.stoppedCounterFraction = 0;
    }
    constexpr float radians = .01745329251994329577f;
    const bool upsideDown = target && std::cos((target->bodyRoll - target->roadRoll) * radians) *
                                              std::cos((target->bodyPitch + target->roadPitch) * radians) <=
                                          -.9f;
    const bool tank = vehicle.nativeDefinition.modelId == 246;
    const float exitCancelDistance = 28.0f;
    if (routine.leaveRequested && routine.targetVisible && planarDistance > exitCancelDistance)
        cancelPoliceCrewDeparture(runtime, vehicle);
    if (!routine.leaveRequested && routine.targetVisible &&
        VcsPoliceVehicle::leaveCar(runtime.crime.vcs, routine.mission, planarDistance, targetDriving,
                                         upsideDown, targetSpeed, routine.stoppedCounter, tank,
                                         actor.routeSeed))
        requestPoliceCrewExit(runtime, vehicle);
    vehicle.siren = EmergencySirenRole(role) && (!routine.leaveRequested || runtime.wanted > 1);
    vehicle.vcsViceExitRequested = vehicle.vcsViceUnit && routine.leaveRequested;
}

namespace {
bool policePresence(const CGame& runtime, const std::vector<CTrafficActor>& pedestrians,
                    const CVector& position, float radius, bool ps2) {
    if (!std::isfinite(radius) || radius < 0)
        return false;
    const auto inside = [&](const CVector& point) {
        if (ps2) {
            const float dx = point.x - position.x;
            const float dy = point.y - position.y;
            const float dz = point.z - position.z;
            return std::sqrt(dx * dx + dy * dy + dz * dz) < radius;
        }
        return std::hypot(point.x - position.x, point.y - position.y, point.z - position.z) < radius;
    };
    // # PS2 checks the officer's model here.
    const auto policeModel = [](uint32_t model) {
        return (model >= 8 && model <= 11) || (model >= 117 && model <= 119);
    };
    for (size_t index = 0; index < pedestrians.size() && index < runtime.pedestrians.size(); ++index) {
        const auto& ped = runtime.pedestrians[index];
        if (ps2) {
            if (policeModel(ped.stats.modelId) && inside(pedestrians[index].position))
                return true;
            continue;
        }
        if (ped.health > 0 && ped.renderAlpha > 0 && ped.state != ePedState::Dead &&
            !ped.fortBaxterSoldier && ped.isPolice(runtime.crime.vcs) && inside(pedestrians[index].position))
            return true;
    }
    for (size_t index = 0; index < runtime.vehiclePositions.size() && index < runtime.vehicles.size();
         ++index) {
        const auto& vehicle = runtime.vehicles[index];
        if (int(index) != runtime.occupiedVehicle && vehicle.health > 0 && !vehicle.wrecked &&
            !vehicle.parked && vehicle.visible && vehicle.clumpVisible && vehicle.renderAlpha > 0 &&
            !vehicle.coopControlled && vehicle.hasDriver &&
            LawEnforcementRole(VehicleServiceRole(runtime, vehicle)) && inside(runtime.vehiclePositions[index]))
            return true;
    }
    if (runtime.missionEnvironment)
        for (const auto& entry : runtime.missionEnvironment->missionCharacters) {
            const auto& ped = entry.second;
            if (ps2) {
                if (!ped.removeFromWorld && policeModel(ped.model) && inside({ped.x, ped.y, ped.z}))
                    return true;
                continue;
            }
            if (ped.alive && ped.health > 0 && ped.visible && !ped.removeFromWorld && ped.type == 6 &&
                inside({ped.x, ped.y, ped.z}))
                return true;
        }
    return false;
}
}

bool PolicePresence(const CGame& runtime, const std::vector<CTrafficActor>& pedestrians,
                    const CVector& position, float radius) {
    const auto* mission = runtime.missionEnvironment;
    const bool psp = mission && mission->objectWorld && mission->objectWorld->nativePsp;
    return policePresence(runtime, pedestrians, position, radius, !psp);
}

void UpdatePoliceCrime(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
                       const CVector& player, float seconds) {
    auto& crime = runtime.crime;
    UpdateWantedSuspension(runtime);
    crime.synchronize(runtime.wanted);
    const int previousWanted = crime.publishedWanted;
    crime.policePresence = [&](const CVector& position, float radius) {
            return policePresence(runtime, pedestrians, position, radius, !world.nativePsp);
        };
    crime.policeAtCrime = policePresence(runtime, pedestrians, player, 14.0f, !world.nativePsp);
    crime.policeNearby = policePresence(runtime, pedestrians, player, 18.0f, !world.nativePsp);
    crime.policeVisible = false;

    struct OfficerContact {
        size_t index = 0;
        float distance = 0;
        bool eligible = false;
        bool protectedPursuit = false;
    };
    std::vector<OfficerContact> contacts;
    contacts.reserve(std::min(pedestrians.size(), runtime.pedestrians.size()));
    const bool pspCopAi = world.nativePsp;
    const bool recentShot = runtime.elapsed >= runtime.playerLastGunshotTime &&
                            runtime.elapsed - runtime.playerLastGunshotTime < 2.0f;
    const bool alarmActive = playerCarAlarmActive(runtime);
    // # On PS2 the sound comes from the car.
    const auto& alarmPosition = alarmActive && size_t(runtime.occupiedVehicle) < runtime.vehiclePositions.size()
                                    ? runtime.vehiclePositions[size_t(runtime.occupiedVehicle)]
                                    : player;
    const auto hearsAlarm = [&](const CVector& position) {
        if (world.nativePsp)
            return std::hypot(position.x - player.x, position.y - player.y, position.z - player.z) < 20.0f;
        const float dx = position.x - alarmPosition.x;
        const float dy = position.y - alarmPosition.y;
        const float dz = position.z - alarmPosition.z;
        return dx * dx + dy * dy + dz * dz < 400.0f;
    };
    for (size_t index = 0; index < pedestrians.size() && index < runtime.pedestrians.size(); ++index) {
        auto& ped = runtime.pedestrians[index];
        const auto& position = pedestrians[index].position;
        if (ped.fortBaxterSoldier || !ped.isPolice(crime.vcs))
            continue;
        ped.policeCanSeePlayer = false;
        if (ped.health <= 0 || ped.state == ePedState::Dead || ped.renderAlpha == 0) {
            if (ped.scriptHandle < 0) {
                ped.policePursuing = false;
                ped.policeLastKnownPositionValid = false;
            }
            continue;
        }
        const float range = std::hypot(position.x - player.x, position.y - player.y, position.z - player.z);
        if (!std::isfinite(range))
            continue;
        if (alarmActive && hearsAlarm(position) && PoliceOfficerInControl(runtime, ped))
            crime.setWantedNoDrop(1, runtime.maxWanted);
        const float sightDistance = VcsPoliceResponse::OfficerSightDistance;
        const bool seen = range <= sightDistance && PoliceOfficerInControl(runtime, ped) &&
                          PoliceLineOfSight(runtime, world, {position.x, position.y, position.z + 1},
                                            {player.x, player.y, player.z + 1}, runtime.occupiedVehicle);
        if (seen)
            crime.policeVisible = true;
        if (ped.scriptHandle >= 0 || ped.serviceVehicleIdentity)
            continue;
        const auto& soundPosition = runtime.playerLastGunshotPosition;
        const float soundRange = std::hypot(position.x - soundPosition.x, position.y - soundPosition.y,
                                            position.z - soundPosition.z);
        const bool heard = recentShot && runtime.playerLastGunshotTime > ped.policeLastHeardAt &&
                           PoliceOfficerInControl(runtime, ped) &&
                           soundRange <= (VcsPoliceResponse::OfficerHearingDistance);
        ped.policeCanSeePlayer = seen;
        if (heard) {
            ped.policeLastHeardAt = runtime.playerLastGunshotTime;
            if (ped.policeLastHeardAt > ped.policeLastSeenAt) {
                ped.policeLastKnownPosition = soundPosition;
                ped.policeLastKnownPositionValid = true;
            }
        }
        if (seen) {
            ped.policeLastSeenAt = runtime.elapsed;
            ped.policeLastKnownPosition = player;
            ped.policeLastKnownPositionValid = true;
        }
        const float lastContact = std::max(ped.policeLastSeenAt, ped.policeLastHeardAt);
        const float observedRange =
            PoliceObservedDistance(position, ped.policeLastKnownPosition, ped.policeLastKnownPositionValid);
        // # PSP CopAI keeps an assigned officer until a pursuit release condition is met.
        const bool remembered =
            ped.policePursuing && ped.policeLastKnownPositionValid &&
            (pspCopAi ||
             (VcsPoliceResponse::continueOfficer(observedRange, runtime.elapsed, lastContact)));
        const bool eligible =
            (seen || heard || remembered) && (ped.policePursuing || PoliceOfficerInControl(runtime, ped));
        const float pursuitRange = pspCopAi ? range : observedRange;
        contacts.push_back({index, pursuitRange, eligible, ped.policePursuing && pursuitRange <= 10.0f});
    }
    if (alarmActive) {
        for (size_t index = 0; index < runtime.vehicles.size() && index < runtime.vehiclePositions.size();
             ++index) {
            const auto& vehicle = runtime.vehicles[index];
            if (int(index) == runtime.occupiedVehicle || vehicle.coopControlled || vehicle.health <= 0 ||
                vehicle.wrecked || vehicle.parked || !vehicle.visible || !vehicle.clumpVisible ||
                vehicle.renderAlpha == 0 || !vehicle.hasDriver ||
                !LawEnforcementRole(VehicleServiceRole(runtime, vehicle)))
                continue;
            const auto& position = runtime.vehiclePositions[index];
            if (hearsAlarm(position)) {
                crime.setWantedNoDrop(1, runtime.maxWanted);
                break;
            }
        }
    }
    const float sensitivity =
        VcsPoliceDispatch::crimeSensitivity(runtime.wantedMultiplier, runtime.killFrenzy.active());
    const bool ignored = PoliceIgnorePlayer(runtime);
    runtime.wanted = crime.update(seconds, runtime.maxWanted, ignored, sensitivity,
                                  runtime.missionEnvironment && runtime.missionEnvironment->germanGame);
    crime.policePresence = {};
    MaintainNeverWanted(runtime);
    if (runtime.wanted > previousWanted)
        runtime.statistics["WantedStarsAttained"] += runtime.wanted - previousWanted;
    else if (previousWanted == 1 && runtime.wanted == 0 && !runtime.cheats.neverWanted && runtime.maxWanted > 0)
        ++runtime.statistics["WantedStarsEvaded"];

    const bool pursuing =
        VcsPoliceDispatch::mayPursue(runtime.wanted, ignored, runtime.playerControl, runtime.busted,
                                           runtime.wastedActive, runtime.health, runtime.visibleArea);
    const unsigned available =
        PoliceBudget(pursuing ? runtime.wanted : 0, crime.vcs).officers;
    // # Retail keeps close incumbents, then replaces the farthest pursuer with a nearer eligible officer. Police vehicles have their own wanted budget.
    std::stable_sort(contacts.begin(), contacts.end(), [&](const OfficerContact& a, const OfficerContact& b) {
        if (a.eligible != b.eligible)
            return a.eligible;
        if (a.protectedPursuit != b.protectedPursuit)
            return a.protectedPursuit;
        if (a.distance != b.distance)
            return a.distance < b.distance;
        return runtime.pedestrians[a.index].policePursuing && !runtime.pedestrians[b.index].policePursuing;
    });

    float nativeTargetSpeed = 0.0f;
    const bool targetDriving =
        runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size();
    if (targetDriving) {
        const auto& vehicle = runtime.vehicles[size_t(runtime.occupiedVehicle)];
        nativeTargetSpeed =
            std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.verticalSpeed) / NativePhysicsRate;
    }
    unsigned activated = 0;
    for (const auto& contact : contacts) {
        auto& officer = runtime.pedestrians[contact.index];
        if (runtime.busted && runtime.arrestOfficer == int(contact.index) && officer.lawArrestTime >= 0)
            continue;
        const bool engage = pursuing && contact.eligible &&
                            (activated < available || contact.protectedPursuit) &&
                            !(targetDriving && (pspCopAi || officer.policeCanSeePlayer) &&
                              VcsLawTask::releaseVehiclePursuit(contact.distance, nativeTargetSpeed));
        if (engage) {
            ++activated;
            officer.policePursuing = true;
            officer.hostile = true;
            if (officer.fleeActive && officer.fleeFromPlayer && PoliceOfficerInControl(runtime, officer))
                officer.clearFlee();
            if (!officer.fleeActive && PoliceOfficerInControl(runtime, officer))
                officer.state = ePedState::Combat;
            ChoosePolicePursuitWeapon(runtime, officer);
        } else if (officer.policePursuing) {
            officer.policePursuing = false;
            officer.lawTask = {};
            officer.lawTarget = {};
            officer.lawCombatAim = false;
            officer.lawCover = {};
            officer.lawCoverDuck = false;
            officer.lawSeekNode = UINT32_MAX;
            officer.lawBlockedNode = UINT32_MAX;
            officer.lawSeekBlockedSeconds = 0;
            officer.lawArrestTime = -1;
            officer.policeLastKnownPositionValid = false;
            if (ignored || runtime.wanted == 0 || runtime.busted || runtime.wastedActive)
                officer.personallyProvoked = false;
            officer.hostile = officer.personallyProvoked || officer.playOptionHostile;
            officer.combatSpeed = 0;
            if (!officer.hostile) {
                officer.melee = {};
                officer.ranged = {};
                officer.fireFlash = 0;
                if (officer.state == ePedState::Combat)
                    officer.state = ePedState::Walk;
            }
        }
    }
}

void DispatchPolice(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& pedestrians,
                    const CVector& player, float cameraYaw, float seconds) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::PoliceDispatch));
    const bool pursuit = VcsPoliceDispatch::mayPursue(
        runtime.wanted, PoliceIgnorePlayer(runtime), runtime.playerControl, runtime.busted,
        runtime.wastedActive, runtime.health, runtime.visibleArea);
    if (!pursuit)
        return;
    const auto role = WantedPoliceRole(runtime.wanted);
    size_t model = ChooseVehicleDriver(role, -1, runtime.pedestrianModelStats, runtime.pedestrianModelRoles,
                                       runtime.populationRandom);
    if (model == SIZE_MAX && role != eServiceRole::Police)
        model = ChooseVehicleDriver(eServiceRole::Police, -1, runtime.pedestrianModelStats,
                                    runtime.pedestrianModelRoles, runtime.populationRandom);
    if (model == SIZE_MAX)
        return;
    CPed officer;
    officer.model = model;
    officer.stats = runtime.pedestrianModelStats[model];
    officer.serviceRole = runtime.pedestrianModelRoles[model];
    InitializePoliceLoadout(runtime, officer);
    DispatchFootPolice(runtime, world, runtime.livePaths, pedestrians, officer, player, cameraYaw, seconds);
}
