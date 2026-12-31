// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PedCollision.h"
#include "src/core/Game.h"
#include "src/weapons/Weapon.h"
#include "src/entities/Physical.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/peds/Sprint.h"
#include "src/vehicles/BikeDynamics.h"
#include "src/vehicles/VehicleContactTimers.h"
#include <limits>

namespace {
using Point = CVector;
namespace Contact = VcsVehicleContact;
constexpr float Radians = .01745329251994329577f;
constexpr float PedRadius = .30f;

bool finite(Point point) {
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

Point interpolate(Point first, Point last, float fraction) {
    return Contact::add(first, Contact::scale(Contact::subtract(last, first), fraction));
}

struct VehicleSweep {
    size_t slot = 0;
    uint64_t identity = 0;
    Point first{}, last{}, velocity{}, angular{};
    float firstHeading = 0, turn = 0;
    float mass = 0, turnMass = 0;
    float radius = 0, minimumZ = 0, maximumZ = 0;
    bool fixed = false;
};

struct PedContact {
    Point point{}, normal{}, velocity{}, vehiclePosition{};
    float fraction = 1, penetration = 0, closingSpeed = 0, impulse = 0;
    bool hit = false, current = false;
};

std::array<float,16> vehicleFrame(const CVehicle& vehicle,
    Point position, float heading) {
    const auto& definition = vehicle.nativeDefinition;
    return VehicleMatrixProduct(VehicleMeshFrame(definition,
        {position.x, position.y, position.z}, heading, definition.previewMinimumZ,
        vehicle.suspension, vehicle.bodyRoll - vehicle.roadRoll,
        vehicle.bodyPitch + vehicle.roadPitch, false), definition.previewRoot);
}

struct ShapeBounds {
    Point minimum{std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::infinity()};
    Point maximum{-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity()};
    float horizontalRadius = 0;
};

ShapeBounds collisionBounds(const CColModel& model,
    const std::array<float,16>& frame, Point origin) {
    ShapeBounds result;
    for (float x : {model.minimum.x, model.maximum.x})
        for (float y : {model.minimum.y, model.maximum.y})
            for (float z : {model.minimum.z, model.maximum.z}) {
                const auto corner = VehicleTransformPoint(frame, {x, y, z});
                result.minimum.x = std::min(result.minimum.x, corner[0]);
                result.minimum.y = std::min(result.minimum.y, corner[1]);
                result.minimum.z = std::min(result.minimum.z, corner[2]);
                result.maximum.x = std::max(result.maximum.x, corner[0]);
                result.maximum.y = std::max(result.maximum.y, corner[1]);
                result.maximum.z = std::max(result.maximum.z, corner[2]);
                result.horizontalRadius = std::max(result.horizontalRadius,
                    std::hypot(corner[0] - origin.x, corner[1] - origin.y));
            }
    return result;
}

bool contactAt(const CVehicle& vehicle, const VehicleSweep& sweep,
    Point pedestrian, float height, float fraction, PedContact& result, float radius = PedRadius) {
    const Point position = interpolate(sweep.first, sweep.last, fraction);
    const float heading = sweep.firstHeading + sweep.turn * fraction;
    const float angle = heading * Radians, cosine = std::cos(angle), sine = std::sin(angle);
    const auto* model = vehicle.nativeDefinition.collision.get();
    std::array<float,16> frame{};
    if (model) {
        frame = vehicleFrame(vehicle, position, heading);
        const auto bounds = collisionBounds(*model, frame, position);
        if (!finite(bounds.minimum) || !finite(bounds.maximum) ||
            pedestrian.x + radius < bounds.minimum.x || pedestrian.x - radius > bounds.maximum.x ||
            pedestrian.y + radius < bounds.minimum.y || pedestrian.y - radius > bounds.maximum.y ||
            pedestrian.z >= bounds.maximum.z - .02f || pedestrian.z + height <= bounds.minimum.z) return false;
    } else if (pedestrian.z >= position.z + vehicle.bodyHeight - .02f ||
        pedestrian.z + height <= position.z + .05f) return false;
    const float dx = pedestrian.x - position.x, dy = pedestrian.y - position.y;
    const float x = dx * cosine + dy * sine, y = dy * cosine - dx * sine;
    const float nearestX = std::clamp(x, -vehicle.halfLength, vehicle.halfLength);
    const float nearestY = std::clamp(y, -vehicle.halfWidth, vehicle.halfWidth);
    float nx = x - nearestX, ny = y - nearestY;
    const float distance = std::hypot(nx, ny);
    if (!model && distance > radius) return false;
    CNativeContact nativeContact;
    if (model) {
        bool collision = false;
        const unsigned spheres = height > .6f ? 4u : 1u;
        for (unsigned sphere = 0; sphere < spheres; ++sphere) {
            const float z = pedestrian.z + std::min(height * .5f, radius) +
                (spheres > 1 ? float(sphere) * (height - 2 * radius) / float(spheres - 1) : 0);
            bool hit = false;
            CNativeContact primitive;
            if (!NativeSphereModelContact({pedestrian.x, pedestrian.y, z},
                std::min(radius, height * .5f), *model,
                frame, hit, &primitive)) return false;
            if (hit && primitive.valid && (!nativeContact.valid || primitive.penetration > nativeContact.penetration))
                nativeContact = primitive;
            collision = collision || hit;
        }
        if (!collision) return false;
    }
    float penetration = std::max(0.0f, radius - distance);
    if (distance > .00001f) {
        nx /= distance;
        ny /= distance;
    } else if (vehicle.halfLength - std::fabs(x) < vehicle.halfWidth - std::fabs(y)) {
        nx = std::copysign(1.0f, x == 0 ? 1 : x);
        ny = 0;
        penetration = vehicle.halfLength + radius - std::fabs(x);
    } else {
        nx = 0;
        ny = std::copysign(1.0f, y == 0 ? 1 : y);
        penetration = vehicle.halfWidth + radius - std::fabs(y);
    }
    result.hit = true;
    result.fraction = fraction;
    result.penetration = penetration;
    result.vehiclePosition = position;
    result.normal = {cosine * nx - sine * ny, sine * nx + cosine * ny, 0};
    const float verticalPenetration = pedestrian.z + height - position.z - .05f;
    if (verticalPenetration < penetration && sweep.velocity.z < 0) {
        result.normal = {0, 0, -1};
        result.penetration = verticalPenetration;
    }
    result.point = {position.x + cosine * nearestX - sine * nearestY,
        position.y + sine * nearestX + cosine * nearestY,
        std::clamp(pedestrian.z + height * .5f, position.z + .05f,
            position.z + vehicle.bodyHeight)};
    if (nativeContact.valid) {
        result.normal = nativeContact.normal;
        result.point = nativeContact.point;
        result.penetration = nativeContact.penetration;
    }
    const Point origin = model ? Point{frame[12],frame[13],frame[14]} : position;
    const Point arm = Contact::subtract(result.point, origin);
    result.velocity = Contact::add(sweep.velocity, Contact::cross(sweep.angular, arm));
    return true;
}

PedContact sweepContact(const CVehicle& vehicle, const VehicleSweep& sweep,
    Point previous, Point current, Point pedVelocity, float height, float pedRadius, float pedMass, bool player) {
    PedContact result;
    const float radius = sweep.radius + pedRadius;
    const Point from = Contact::subtract(previous, sweep.first);
    const Point to = Contact::subtract(current, sweep.last);
    const Point delta = Contact::subtract(to, from);
    const float denominator = delta.x * delta.x + delta.y * delta.y;
    const float closest = denominator > .000001f ?
        std::clamp(-(from.x * delta.x + from.y * delta.y) / denominator, 0.0f, 1.0f) : 0;
    if (std::hypot(from.x + delta.x * closest, from.y + delta.y * closest) > radius ||
        std::min(from.z, to.z) >= sweep.maximumZ ||
        std::max(from.z, to.z) + height <= sweep.minimumZ) return result;
    const float travel = std::hypot(delta.x, delta.y, delta.z) +
        std::fabs(sweep.turn * Radians) * radius;
    if (!std::isfinite(travel) || travel > 76.8f) return result;
    const unsigned steps = std::max(1u, unsigned(std::ceil(travel / .075f)));
    if (steps > 1024) return result;
    for (unsigned sample = 0; sample <= steps; ++sample) {
        const float fraction = float(sample) / float(steps);
        if (!contactAt(vehicle, sweep, interpolate(previous, current, fraction),
            height, fraction, result, pedRadius)) continue;
        if (sample) {
            float first = float(sample - 1) / float(steps), last = fraction;
            for (unsigned iteration = 0; iteration < 10; ++iteration) {
                const float middle = (first + last) * .5f;
                PedContact refined;
                if (contactAt(vehicle, sweep, interpolate(previous, current, middle),
                    height, middle, refined, pedRadius)) { last = middle; result = refined; }
                else first = middle;
            }
        }
        break;
    }
    if (!result.hit) return result;
    PedContact last;
    result.current = contactAt(vehicle, sweep, current, height, 1, last, pedRadius);
    const Point relative = Contact::subtract(result.velocity, pedVelocity);
    result.closingSpeed = std::max(0.0f, Contact::dot(relative, result.normal));
    const auto& definition = vehicle.nativeDefinition;
    const auto frame = vehicleFrame(vehicle, result.vehiclePosition,
        sweep.firstHeading + sweep.turn * result.fraction);
    const bool unbalanced=vehicle.abandonedBody&&!vehicle.hasDriver&&!vehicle.missionDriver&&
        !vehicle.bikeStandingOverride&&!vehicle.bikeBeingPickedUp;
    const auto center = VehicleTransformPoint(frame,
        VcsBikeDynamics::centerOfMass(definition,vehicle.bikeLeanInput,unbalanced));
    const Point arm{result.point.x - center[0], result.point.y - center[1], result.point.z - center[2]};
    const Point lever = Contact::cross(arm, result.normal);
    result.impulse = NativePedVehicleImpulse(result.closingSpeed, pedMass,
        sweep.mass, sweep.turnMass, Contact::dot(lever, lever), sweep.fixed,
        player && (!vehicle.hasDriver || vehicle.wrecked));
    return result;
}

float animationDuration(const CGame& runtime, int animation) {
    if (runtime.missionEnvironment && runtime.missionEnvironment->animationDuration) {
        const float duration = runtime.missionEnvironment->animationDuration(0, animation);
        if (std::isfinite(duration) && duration > 0) return duration;
    }
    if (runtime.reactionBindings.duration) {
        const float duration = runtime.reactionBindings.duration(animation, 0);
        if (std::isfinite(duration) && duration > 0) return duration;
    }
    return 0;
}

void beginFall(CGame& runtime, CBulletReaction& reaction,
    uint8_t direction, Point velocity, bool player, bool fatal) {
    if (reaction.knockdown) {
        if (fatal) reaction.dying = true;
        return;
    }
    CVcsPedFallState fall;
    fall.fallAnimation = (28) + direction;
    uint16_t flags = 0;
    if (runtime.missionEnvironment && runtime.missionEnvironment->animationAssociationFlags)
        runtime.missionEnvironment->animationAssociationFlags(0, fall.fallAnimation, flags);
    else if (runtime.reactionBindings.associationFlags)
        runtime.reactionBindings.associationFlags(fall.fallAnimation, 0, flags);
    fall.getUpAnimation = VcsPedGetUpAnimation(flags);
    fall.fallDuration = animationDuration(runtime, fall.fallAnimation);
    fall.getUpDuration = animationDuration(runtime, fall.getUpAnimation);
    if (!reaction.entitySeedInitialized && !player) {
        reaction.entitySeed = runtime.missionEnvironment ?
            uint8_t(runtime.missionEnvironment->nextNativeRandom()) : 0;
        reaction.entitySeedInitialized = true;
    }
    const auto* environment = runtime.missionEnvironment;
    const uint32_t now = environment ? environment->gameMilliseconds : runtime.trafficClockMilliseconds;
    fall.getUpAfter = VcsPedGetUpDeadline(now, fall.fallDuration,
        player ? 0 : reaction.entitySeed, player || !environment ? 0 : environment->nativeFrameCounter,
        fall.fallDuration > 0 ? (player ? 500 : 1000) : 2000);
    fall.velocity = {velocity.x, velocity.y, velocity.z};
    reaction.fall = fall;
    reaction.knockdown = true;
    reaction.vehicleImpact = true;
    reaction.dying = fatal;
    reaction.recoveryBlocked = false;
    reaction.animation = fatal || fall.fallDuration <= 0 ? -1 : fall.fallAnimation;
    reaction.duration = fall.fallDuration;
    reaction.startedAt = runtime.elapsed;
}

void applyRecoil(CVehicle& vehicle, const VehicleSweep& sweep,
    const PedContact& contact, float nativeRecoil) {
    if (sweep.fixed || vehicle.coopControlled) return;
    const float force = contact.impulse / 10.0f +
        nativeRecoil * std::min(sweep.mass / 1400.0f, 1.0f);
    const float angle = (sweep.firstHeading + sweep.turn) * Radians;
    const Point currentVelocity{std::cos(angle) * vehicle.speed - std::sin(angle) * vehicle.lateralSpeed,
        std::sin(angle) * vehicle.speed + std::cos(angle) * vehicle.lateralSpeed, vehicle.verticalSpeed};
    const float available = std::max(0.0f, Contact::dot(currentVelocity, contact.normal));
    const float change = std::min({contact.closingSpeed, available, force * 50.0f / sweep.mass});
    vehicle.speed -= (contact.normal.x * std::cos(angle) + contact.normal.y * std::sin(angle)) * change;
    vehicle.lateralSpeed -= (-contact.normal.x * std::sin(angle) + contact.normal.y * std::cos(angle)) * change;
    RecordVehiclePedestrianRecoil(vehicle,force,Contact::scale(contact.normal,-1));
    vehicle.bodyContact = true;
}

enum class VictimKind { Player, Ambient, Mission };

struct Victim {
    VictimKind kind;
    int32_t index;
    Point position{}, velocity{};
    float heading = 0, health = 0, mass = 70;
    CPedVehicleContactState* contact = nullptr;
    CBulletReaction* reaction = nullptr;
};

bool damageVictim(CGame& runtime, const Victim& victim,
    size_t vehicleIndex, float amount, int32_t weapon, uint8_t direction, Point source,
    uint8_t piece = 0) {
    const auto& vehicle = runtime.vehicles[vehicleIndex];
    const bool playerAttack = int32_t(vehicleIndex) == runtime.occupiedVehicle && runtime.playerVehicleSeat < 0;
    if (victim.kind == VictimKind::Player)
        return runtime.inflictDamage(amount, 8, weapon, true, piece, direction, false, &source);
    if (victim.kind == VictimKind::Ambient) {
        auto& ped = runtime.pedestrians[size_t(victim.index)];
        const float before = ped.health + ped.armour;
        DamageGamePedWithVehicle(runtime, size_t(victim.index), amount,
            victim.position, playerAttack, weapon, direction, source, piece);
        return ped.health + ped.armour < before;
    }
    auto& environment = *runtime.missionEnvironment;
    auto& character = environment.missionCharacters.at(victim.index);
    const float before = character.health + character.armour;
    CMissionCharacterDamage request;
    request.handle = victim.index;
    request.model = character.model;
    request.amount = amount;
    request.playerAttack = playerAttack;
    request.kind = 8;
    request.weapon = weapon;
    request.sourceKind = uint8_t(CScriptWorld::DamageSourceKind::Vehicle);
    request.sourceHandle = vehicle.scriptHandle;
    request.attackTime = runtime.elapsed;
    request.hitDirection = direction;
    request.hitPiece = piece;
    if (!runtime.routeMissionCharacterDamage || !runtime.routeMissionCharacterDamage(request))
        ApplyMissionCharacterDamage(runtime, request);
    const bool accepted = character.health + character.armour < before;
    if (accepted && playerAttack)
        runtime.crime.report(eCrime::Runover, victim.position, runtime.elapsed,
            character.type == 6, uint32_t(victim.index));
    return accepted;
}

float victimHealth(const CGame& runtime, const Victim& victim) {
    if (victim.kind == VictimKind::Player) return runtime.health;
    if (victim.kind == VictimKind::Ambient) return runtime.pedestrians[size_t(victim.index)].health;
    return runtime.missionEnvironment->missionCharacters.at(victim.index).health;
}

void stopVictim(CGame& runtime, const Victim& victim) {
    if (victim.kind != VictimKind::Player) {
        const auto kind = victim.kind == VictimKind::Ambient ?
            eReactionTargetKind::Ambient : eReactionTargetKind::Mission;
        if (runtime.playerReaction.target.kind == kind &&
            runtime.playerReaction.target.handle == victim.index) runtime.playerReaction.clearAction();
    }
    if (victim.kind == VictimKind::Player) {
        runtime.playerMelee = {};
        runtime.playerReaction.clearAction();
        runtime.playerCrouchPose = {};
        runtime.playerFall = {};
        runtime.jumpLaunching = false;
        runtime.landingTime = 0;
        runtime.grounded = false;
        runtime.verticalSpeed = victim.reaction->fall.velocity[2];
        runtime.movementSpeed = runtime.playerMoveBlend = 0;
        runtime.playerStopVariant = -1;
        runtime.playerStopTime = 0;
        ResetPlayerSprint(runtime);
        ClearGameTarget(runtime);
    } else if (victim.kind == VictimKind::Ambient) {
        auto& ped = runtime.pedestrians[size_t(victim.index)];
        ped.melee = {};
        ped.ranged = {};
        ped.contact.clear();
        ped.clearGunThreat();
        ped.combatSpeed = ped.fireFlash = 0;
    } else {
        auto& combat = runtime.missionCombat[victim.index];
        auto& character = runtime.missionEnvironment->missionCharacters.at(victim.index);
        combat.melee = {};
        combat.contact.clear();
        combat.crouchPose = {};
        combat.fall = {};
        combat.landingTime = 0;
        combat.grounded = false;
        combat.verticalSpeed = combat.bulletReaction.fall.velocity[2];
        character.movementSpeed = 0;
        if (character.health > 0) {
            character.animationId = -1;
            character.waitState = 0;
            runtime.missionEnvironment->pedAnimationRequests.erase(victim.index);
            runtime.missionEnvironment->scriptedCharacterAnimations.erase(victim.index);
        }
    }
}

void moveVictim(CGame& runtime, const CWorld& world,
    Victim& victim, Point displacement, int32_t ignoredVehicle) {
    if (!finite(displacement)) return;
    if (victim.kind == VictimKind::Player) {
        victim.contact->displacement = Contact::add(victim.contact->displacement, displacement);
        return;
    }
    const Point desired = Contact::add(victim.position, displacement);
    const auto movement = MoveGameCharacter(world, runtime, victim.position, desired,
        victim.kind == VictimKind::Ambient ? victim.index : INT32_MAX, false, false, false, ignoredVehicle);
    if (movement.clear) victim.position = movement.position;
}

void processVictim(CGame& runtime, const CWorld& world,
    Victim& victim, const std::vector<VehicleSweep>& sweeps, float seconds,
    int32_t ignoredVehicle = -1) {
    auto& state = *victim.contact;
    auto& reaction = *victim.reaction;
    float standingHeight = 1.7f, radius = PedRadius;
    if (victim.kind == VictimKind::Ambient) {
        const auto& zombie = runtime.pedestrians[size_t(victim.index)].zombie;
        standingHeight *= CBrawnZombie::bodyScale(zombie.tyrant,zombie.lanky);
        radius *= CBrawnZombie::widthScale(zombie.tyrant,zombie.lanky);
    }
    if (!finite(victim.position) || !finite(victim.velocity)) { state = {}; return; }
    Point previous = state.previousPositionValid && finite(state.previousPosition) ?
        state.previousPosition : victim.position;
    const float travelled = std::hypot(victim.position.x - previous.x,
        victim.position.y - previous.y, victim.position.z - previous.z);
    if (travelled > std::max(2.0f, (std::hypot(victim.velocity.x, victim.velocity.y) + 5) * seconds)) {
        previous = victim.position;
        state.touchingVehicles.clear();
    }
    reaction.recoveryBlocked = false;
    std::vector<CPedVehicleContactState::Touch> touching;
    bool crushed = false;
    for (const auto& sweep : sweeps) {
        if (victim.kind == VictimKind::Player && int32_t(sweep.slot) == ignoredVehicle) continue;
        auto& vehicle = runtime.vehicles[sweep.slot];
        const bool down = reaction.knockdown && !reaction.fall.recovering;
        const float height = down ? .5f : standingHeight;
        const auto contact = sweepContact(vehicle, sweep, previous, victim.position,
            victim.velocity, height, radius, victim.mass, victim.kind == VictimKind::Player);
        if (!contact.hit) continue;
        const auto prior = std::find_if(state.touchingVehicles.begin(),state.touchingVehicles.end(),
            [&](const auto& touch){return touch.identity==sweep.identity;});
        const bool wasTouching = prior != state.touchingVehicles.end();
        const bool wasPushing = wasTouching && prior->pushing;
        const bool impactApplied = wasTouching && prior->impactApplied;
        const bool pushing = contact.closingSpeed > .001f && contact.impulse > 0;
        if (contact.current) touching.push_back({sweep.identity,pushing,impactApplied});
        if (down && contact.current && !vehicle.nativeDefinition.twoWheels()) {
            reaction.recoveryBlocked = true;
            const uint32_t now = runtime.missionEnvironment ? runtime.missionEnvironment->gameMilliseconds :
                runtime.trafficClockMilliseconds;
            const bool controlsDisabled = runtime.missionEnvironment && !runtime.missionEnvironment->control;
            if (!crushed && reaction.fall.grounded && reaction.fall.getUpAfter < now &&
                (victim.kind == VictimKind::Player || controlsDisabled)) {
                damageVictim(runtime, victim, sweep.slot,
                    victim.kind == VictimKind::Player ? seconds * 50.0f : 1000.0f,
                    NativeRunoverWeapon(runtime.crime.vcs), 0, contact.vehiclePosition);
                crushed = true;
                if (victimHealth(runtime, victim) <= 0) reaction.dying = true;
            }
        }
        if (!pushing) continue;
        const float approach = Contact::dot(contact.velocity, contact.normal);
        const auto policy = NativeVehiclePedImpact(victim.kind == VictimKind::Player,
            down, contact.impulse, approach, std::hypot(contact.velocity.x, contact.velocity.y, contact.velocity.z),
            contact.normal.z, wasPushing);
        uint8_t direction = NativeHitDirection(victim.heading,
            -contact.velocity.x, -contact.velocity.y);
        bool accepted = false;
        const bool newImpact = !impactApplied && policy.damage > 0;
        if (newImpact) {
            if (contact.current) touching.back().impactApplied = true;
            int32_t weapon = NativeRammedWeapon(runtime.crime.vcs);
            uint8_t piece = 0;
            Point velocity = Contact::add(victim.velocity,
                Contact::scale(contact.normal, contact.impulse * 50.0f / victim.mass));
            if (policy.carriedVelocity > 0)
                velocity = Contact::scale(contact.velocity, policy.carriedVelocity);
            velocity.z = std::max(0.0f, victim.velocity.z);
            if (policy.lethal) {
                const auto nextRandom = [&]() {
                    if (runtime.missionEnvironment) return runtime.missionEnvironment->nextNativeRandom();
                    runtime.combatRandom = runtime.combatRandom * 1664525u + 1013904223u;
                    return runtime.combatRandom;
                };
                const uint32_t random = nextRandom();
                const float angle = (sweep.firstHeading + sweep.turn * contact.fraction) * Radians;
                const Point offset = Contact::subtract(interpolate(previous, victim.position,
                    contact.fraction), contact.vehiclePosition);
                const float along = offset.x * std::cos(angle) + offset.y * std::sin(angle);
                const float across = -offset.x * std::sin(angle) + offset.y * std::cos(angle);
                const float forwardSpeed = contact.velocity.x * std::cos(angle) + contact.velocity.y * std::sin(angle);
                bool runover = false;
                if (forwardSpeed >= 0) {
                    if (std::fabs(across) > vehicle.halfWidth * .99f) {
                        piece = across <= 0 ? 2 : 3;
                        runover = std::fabs(along) < vehicle.halfLength * .85f;
                    } else if ((along <= .1f || (random & 3u) <= 1u) && (random & 3u) != 0) {
                        piece = 6;
                        runover = true;
                    } else {
                        piece = 1;
                        const float roof = contact.vehiclePosition.z + vehicle.bodyHeight;
                        float originOffset = 1.04f;
                        if (runtime.missionEnvironment && runtime.missionEnvironment->characterOriginOffset) {
                            float decoded = 0;
                            const int32_t handle = victim.kind == VictimKind::Player ?
                                (0) : victim.kind == VictimKind::Mission ? victim.index : -1;
                            if (handle >= 0 && runtime.missionEnvironment->characterOriginOffset(handle, decoded) &&
                                std::isfinite(decoded)) originOffset = decoded;
                        }
                        const float clearance = roof - victim.position.z - originOffset;
                        const float upward = (1.5f + float(nextRandom() & 255u) * .002f) *
                            clearance * std::hypot(contact.velocity.x, contact.velocity.y) /
                            std::max(.1f, vehicle.halfLength);
                        const Point travelDirection = Contact::unit(contact.velocity);
                        velocity = Contact::scale(travelDirection, upward * .2f);
                        velocity.z += upward * ((direction == 1 || direction == 3) ? 1.5f : 1.0f);
                        direction = uint8_t((direction + 2) & 3u);
                    }
                }
                if (runover) {
                    weapon = NativeRunoverWeapon(runtime.crime.vcs);
                    velocity = Contact::scale(contact.velocity, .9f);
                    velocity.z = 0;
                    if (direction == 1 || direction == 3) direction = 2;
                }
            }
            accepted = damageVictim(runtime, victim, sweep.slot, policy.damage,
                weapon, direction, contact.vehiclePosition, piece);
            if (accepted || !policy.lethal) {
                beginFall(runtime, reaction, direction, velocity,
                    victim.kind == VictimKind::Player, victimHealth(runtime, victim) <= 0);
                reaction.fall.sourceVehicle = int32_t(sweep.slot);
                reaction.sourceVehicleIdentity = sweep.identity;
                stopVictim(runtime, victim);
            }
        }
        if (!wasPushing || newImpact) applyRecoil(vehicle, sweep, contact, accepted ? policy.recoilForce : 0);
        const bool approachingDoor = victim.kind == VictimKind::Player &&
            PlayerSeekingVehicle(runtime,sweep.slot);
        if (!down && !reaction.knockdown && contact.current && !approachingDoor) {
            PedContact endpoint;
            if (contactAt(vehicle, sweep, victim.position, height, 1, endpoint, radius))
                moveVictim(runtime, world, victim,
                    Contact::scale(endpoint.normal, endpoint.penetration + .005f), int32_t(sweep.slot));
        }
    }
    state.touchingVehicles = std::move(touching);
    state.previousPosition = victim.position;
    state.previousPositionValid = true;
}

void applyPlayerWheelBodyBumps(CGame& runtime,
    const std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& vehicles,float seconds) {
    if(runtime.occupiedVehicle<0||runtime.playerVehicleSeat>=0)return;
    const size_t slot=size_t(runtime.occupiedVehicle);
    if(slot>=vehicles.size()||slot>=runtime.vehicles.size())return;
    auto& vehicle=runtime.vehicles[slot];
    const auto& definition=vehicle.nativeDefinition;
    if(vehicle.abandonedBody||vehicle.wrecked||vehicle.positionFrozen||vehicle.craneCarried||
        !vehicle.collisionEnabled||!vehicle.contactsValid||vehicles[slot].water||
        definition.domain!=eVehicleDomain::Road||
        (definition.nativeType!=0&&!definition.twoWheels()))return;
    const auto frame=vehicleFrame(vehicle,vehicles[slot].position,vehicles[slot].yaw);
    const float vertical=vehicle.grounded?vehicle.suspensionVelocity:vehicle.verticalSpeed;
    const float impulse=NativeWheelBodyImpulse(definition.nativeType==0,vehicle.mass,
        vehicle.speed*vehicle.speed+vehicle.lateralSpeed*vehicle.lateralSpeed+vertical*vertical,
        frame[10],seconds);
    const float turnMass=definition.turnMass*vehicle.turnMassMultiplier*(vehicle.heavy?5.0f:1.0f);
    if(!(impulse>0)||!std::isfinite(turnMass)||turnMass<=0)return;
    std::vector<Point> bodies;
    for(size_t index=0;index<pedestrians.size()&&index<runtime.pedestrians.size();++index) {
        const auto& ped=runtime.pedestrians[index];
        if(ped.serviceVehicleIdentity||ped.water.active||
            (ped.scriptHandle>=0&&runtime.missionEnvironment&&
             runtime.missionEnvironment->missionCharacters.count(ped.scriptHandle)))continue;
        const bool down=ped.bulletReaction.knockdown&&!ped.bulletReaction.fall.recovering;
        if(ped.health<=0||down)bodies.push_back(pedestrians[index].position);
    }
    if(runtime.missionEnvironment)for(const auto& entry:runtime.missionEnvironment->missionCharacters) {
        const auto& character=entry.second;
        if(character.removeFromWorld||character.vehicle>=0||character.attached||
            !character.collisionEnabled||!character.loadCollision)continue;
        const auto combat=runtime.missionCombat.find(entry.first);
        bool down=combat!=runtime.missionCombat.end()&&combat->second.bulletReaction.knockdown&&
            !combat->second.bulletReaction.fall.recovering;
        const auto fall=runtime.missionEnvironment->vcsPedFalls.find(entry.first);
        if(fall!=runtime.missionEnvironment->vcsPedFalls.end()&&!fall->second.recovering&&
            VcsBikeFallAnimation(fall->second.fallAnimation))down=true;
        if(!character.alive||character.health<=0||down)
            bodies.push_back({character.x,character.y,character.z});
    }
    if(bodies.empty())return;
    const auto center=VehicleTransformPoint(frame,
        VcsBikeDynamics::centerOfMass(definition,vehicle.bikeLeanInput,false));
    Point angular{};
    const size_t wheels=std::min(definition.wheels.size(),definition.twoWheels()?size_t(2):size_t(4));
    for(size_t wheel=0;wheel<wheels;++wheel) {
        const size_t line=definition.twoWheels()?
            VcsVehicleContactTimers::bikeSelectedContactLine(vehicle.wheelLineFractions,wheel):wheel;
        if(!vehicle.wheelContacts[line])continue;
        const auto point=vehicle.wheelContactPoints[line];
        const bool contact=std::any_of(bodies.begin(),bodies.end(),
            [&](Point body){return WheelTouchesFallenPed(point,body);});
        if(!contact)continue;
        const Point arm{point.x-center[0],point.y-center[1],point.z-center[2]};
        angular=Contact::add(angular,Contact::scale(Contact::cross(arm,{0,0,impulse}),1/turnMass));
    }
    const auto rates=Contact::eulerRatesFromAngularVelocity(angular,vehicles[slot].yaw*Radians,
        (vehicle.bodyPitch+vehicle.roadPitch)*Radians);
    vehicle.springPitchVelocity+=rates.x;
    vehicle.springRollVelocity+=rates.y;
    vehicle.yawVelocity+=rates.z/Radians;
}

int32_t exitedVehicleContactToIgnore(CGame& runtime,
    const std::vector<VehicleSweep>& sweeps,Point player) {
    if(runtime.exitedVehicleSlot<0||!runtime.exitedVehicleIdentity)return -1;
    const auto matching=std::find_if(sweeps.begin(),sweeps.end(),[&](const VehicleSweep& sweep) {
        return int32_t(sweep.slot)==runtime.exitedVehicleSlot&&
            sweep.identity==runtime.exitedVehicleIdentity;
    });
    if(matching==sweeps.end()||matching->slot>=runtime.vehicles.size()) {
        runtime.exitedVehicleSlot=-1;
        runtime.exitedVehicleIdentity=0;
        return -1;
    }
    const int32_t ignored=runtime.exitedVehicleSlot;
    PedContact overlap;
    if(!contactAt(runtime.vehicles[matching->slot],*matching,player,1.7f,1.0f,overlap)) {
        runtime.exitedVehicleSlot=-1;
        runtime.exitedVehicleIdentity=0;
    }
    return ignored;
}
}

void UpdateVehiclePedestrianImpacts(CGame& runtime,
    const CWorld& world, std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& vehicles,
    const std::vector<CTrafficActor>& vehicleStarts, const Point& player, float seconds) {
    if (runtime.paused || runtime.pauseMenu || !std::isfinite(seconds) || seconds <= 0) return;
    const float step = std::min(seconds, .1f);
    const bool cinematic = runtime.missionEnvironment && runtime.missionEnvironment->cutscene.playing;
    std::vector<VehicleSweep> sweeps;
    for (size_t index = 0; index < vehicles.size() && index < runtime.vehicles.size(); ++index) {
        auto& vehicle = runtime.vehicles[index];
        const auto& actor = vehicles[index];
        auto& previous = vehicle.pedestrianSweep;
        const auto& definition = vehicle.nativeDefinition;
        const bool identityChanged = previous.model != definition.modelId;
        if (!previous.identity || identityChanged) previous.identity = runtime.nextVehiclePedContactIdentity++;
        if (!runtime.nextVehiclePedContactIdentity) ++runtime.nextVehiclePedContactIdentity;
        VehicleSweep sweep;
        sweep.slot = index;
        sweep.identity = previous.identity;
        const bool continuous = previous.initialized && !identityChanged &&
            finite(previous.position) && std::isfinite(previous.heading);
        sweep.first = continuous ? previous.position :
            index < vehicleStarts.size() ? vehicleStarts[index].position : actor.position;
        sweep.firstHeading = continuous ? previous.heading :
            index < vehicleStarts.size() ? vehicleStarts[index].yaw : actor.yaw;
        sweep.last = actor.position;
        sweep.turn = std::remainder(actor.yaw - sweep.firstHeading, 360.0f);
        previous.position = actor.position;
        previous.heading = actor.yaw;
        previous.model = definition.modelId;
        previous.initialized = !cinematic && vehicle.collisionEnabled && !vehicle.craneCarried;
        if (!previous.initialized || actor.water || definition.domain != eVehicleDomain::Road ||
            !finite(actor.position) || !std::isfinite(actor.yaw) ||
            !(vehicle.halfLength > 0) || !(vehicle.halfWidth > 0) || !(vehicle.bodyHeight > 0)) continue;
        const float angle = actor.yaw * Radians;
        sweep.velocity = {std::cos(angle) * vehicle.speed - std::sin(angle) * vehicle.lateralSpeed,
            std::sin(angle) * vehicle.speed + std::cos(angle) * vehicle.lateralSpeed,
            definition.hasNativeSuspension && vehicle.grounded ? vehicle.suspensionVelocity : vehicle.verticalSpeed};
        sweep.angular = Contact::angularVelocityFromEulerRates(
            {vehicle.springPitchVelocity, vehicle.springRollVelocity, vehicle.yawVelocity * Radians},
            angle, (vehicle.bodyPitch + vehicle.roadPitch) * Radians);
        sweep.angular = Contact::add(sweep.angular,
            {vehicle.angularVelocity[0], vehicle.angularVelocity[1], vehicle.angularVelocity[2]});
        sweep.mass = std::max(1.0f, vehicle.mass);
        sweep.turnMass = definition.turnMass > 0 ?
            definition.turnMass * vehicle.turnMassMultiplier * (vehicle.heavy ? 5.0f : 1.0f) :
            sweep.mass * (vehicle.halfLength * vehicle.halfLength + vehicle.halfWidth * vehicle.halfWidth) / 3;
        sweep.fixed = vehicle.positionFrozen;
        if (sweep.fixed) { sweep.velocity = {}; sweep.angular = {}; }
        const float travel = std::hypot(sweep.last.x - sweep.first.x,
            sweep.last.y - sweep.first.y, sweep.last.z - sweep.first.z);
        const float speed = std::hypot(sweep.velocity.x, sweep.velocity.y, sweep.velocity.z);
        const float ratedSpeed = std::isfinite(vehicle.handlingTopSpeed) ?
            std::max(0.0f, vehicle.handlingTopSpeed) : 0;
        const float travelLimit = std::max(2.0f, std::max(speed, ratedSpeed) * step * 2 + .5f);
        if (!finite(sweep.velocity) || !finite(sweep.angular) ||
            !std::isfinite(sweep.turnMass) || sweep.turnMass <= 0 ||
            travel > travelLimit || std::fabs(sweep.turn) > 90) continue;
        if (!sweep.fixed && travel > .001f) {
            const Point measured = Contact::scale(Contact::subtract(sweep.last, sweep.first), 1 / step);
            if (Contact::dot(measured, sweep.velocity) >= 0 &&
                Contact::dot(measured, measured) > Contact::dot(sweep.velocity, sweep.velocity))
                sweep.velocity = measured;
        }
        if (!sweep.fixed && std::fabs(sweep.turn) > .001f) {
            const float measuredYaw = sweep.turn * Radians / step;
            if (measuredYaw * sweep.angular.z >= 0 && std::fabs(measuredYaw) > std::fabs(sweep.angular.z))
                sweep.angular.z = measuredYaw;
        }
        sweep.minimumZ = .05f;
        sweep.maximumZ = vehicle.bodyHeight;
        sweep.radius = std::hypot(vehicle.halfLength, vehicle.halfWidth);
        if (definition.collision) {
            const auto bounds = collisionBounds(*definition.collision, vehicleFrame(vehicle, {}, 0), {});
            if (!finite(bounds.minimum) || !finite(bounds.maximum) || !std::isfinite(bounds.horizontalRadius))
                continue;
            sweep.minimumZ = bounds.minimum.z;
            sweep.maximumZ = bounds.maximum.z;
            sweep.radius = bounds.horizontalRadius;
        }
        sweeps.push_back(sweep);
    }
    auto* environment = runtime.missionEnvironment;
    const int32_t target = runtime.transitionVehicle;
    const bool seeking = target >= 0 && size_t(target) < vehicles.size() &&
        PlayerSeekingVehicle(runtime,size_t(target)) && PlayerCanCancelHijack(runtime);
    const bool playerEligible = runtime.health > 0 && runtime.occupiedVehicle < 0 &&
        (seeking || runtime.vehicleAction == eVehicleAction::None) && runtime.entryTransition < 0 &&
        !runtime.playerWater.active && !runtime.playerJetSkiFallActive &&
        !runtime.vehicleExitPose.active && runtime.debugMovement == eDebugMovement::Walking &&
        !cinematic && (!environment || (environment->playerCollisionEnabled &&
            !environment->playerPositionFrozen && !environment->playerWarped &&
            !environment->activeVcsCharacterAttachment(0) &&
            environment->playerAttachedVehicle < 0));
    if (playerEligible) {
        const int32_t ignoredVehicle=exitedVehicleContactToIgnore(runtime,sweeps,player);
        Victim victim{VictimKind::Player, -1, player, runtime.pedestrianContactPlayerVelocity,
            environment ? environment->heading + 90 : 0, runtime.health,
            std::max(1.0f, runtime.playerMass), &runtime.playerVehicleContact, &runtime.playerBulletReaction};
        if (victim.reaction->knockdown) victim.velocity = {victim.reaction->fall.velocity[0],
            victim.reaction->fall.velocity[1], victim.reaction->fall.velocity[2]};
        else victim.velocity.z = runtime.verticalSpeed;
        processVictim(runtime, world, victim, sweeps, step,ignoredVehicle);
        if (seeking && victim.reaction->knockdown && runtime.transitionVehicle == target)
            CancelManualVehicleEntry(runtime,world,vehicles,victim.position);
    } else {
        runtime.playerVehicleContact = {};
        if(runtime.occupiedVehicle>=0||runtime.health<=0||cinematic||
            (environment&&environment->playerWarped)) {
            runtime.exitedVehicleSlot=-1;
            runtime.exitedVehicleIdentity=0;
        }
    }
    for (size_t index = 0; index < pedestrians.size() && index < runtime.pedestrians.size(); ++index) {
        auto& ped = runtime.pedestrians[index];
        auto& actor = pedestrians[index];
        if (cinematic || ped.formingTyrant() || ped.health <= 0 || ped.serviceVehicleIdentity || ped.water.active ||
            (ped.scriptHandle >= 0 && environment && environment->missionCharacters.count(ped.scriptHandle))) {
            ped.vehicleContact = {};
            continue;
        }
        Victim victim{VictimKind::Ambient, int32_t(index), actor.position, ped.contact.velocity,
            actor.yaw, ped.health, 70, &ped.vehicleContact, &ped.bulletReaction};
        if (victim.reaction->knockdown) victim.velocity = {victim.reaction->fall.velocity[0],
            victim.reaction->fall.velocity[1], victim.reaction->fall.velocity[2]};
        processVictim(runtime, world, victim, sweeps, step);
        actor.position = victim.position;
    }
    if (environment) for (auto& entry : environment->missionCharacters) {
        auto& character = entry.second;
        auto& combat = runtime.missionCombat[entry.first];
        if (cinematic || !character.alive || character.health <= 0 || character.removeFromWorld ||
            character.vehicle >= 0 || character.attached || character.positionFrozen ||
            !character.collisionEnabled || !character.loadCollision || character.networkControlled ||
            combat.water.active || environment->vcsPedFalls.count(entry.first) ||
            environment->characterVehicleTasks.count(entry.first)) {
            combat.vehicleContact = {};
            continue;
        }
        Victim victim{VictimKind::Mission, entry.first, {character.x, character.y, character.z},
            combat.contact.velocity, character.heading + 90, character.health, 70,
            &combat.vehicleContact, &combat.bulletReaction};
        if (victim.reaction->knockdown) victim.velocity = {victim.reaction->fall.velocity[0],
            victim.reaction->fall.velocity[1], victim.reaction->fall.velocity[2]};
        else victim.velocity.z = combat.verticalSpeed;
        processVictim(runtime, world, victim, sweeps, step);
        character.x = victim.position.x;
        character.y = victim.position.y;
        character.z = victim.position.z;
    }
    if(!cinematic)applyPlayerWheelBodyBumps(runtime,pedestrians,vehicles,step);
}

void ApplyPlayerVehicleDisplacement(CGame& runtime,
    const CWorld& world, Point& player) {
    const Point displacement = runtime.playerVehicleContact.displacement;
    runtime.playerVehicleContact.displacement = {};
    if (runtime.missionEnvironment && (runtime.missionEnvironment->playerWarped ||
        runtime.missionEnvironment->playerPositionFrozen || runtime.missionEnvironment->cutscene.playing)) {
        runtime.playerVehicleContact = {};
        return;
    }
    if (!finite(displacement) || Contact::dot(displacement, displacement) <= 0) return;
    const auto movement = MoveGameCharacter(world, runtime, player,
        Contact::add(player, displacement), -1, false, false, false);
    if (movement.clear) player = movement.position;
    runtime.playerPosition = player;
}
