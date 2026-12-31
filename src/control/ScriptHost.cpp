// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ScriptHost.h"
#include "ScriptStreaming.h"
#include "EmpireEntities.h"
#include "src/core/RemoteCamera.h"
#include "src/peds/PedAppearance.h"
#include "src/world/SafehouseGarages.h"
#include "src/animation/CutsceneMgr.h"
#include "src/core/HostQueries.h"
#include "src/peds/PlayerPed.h"
#include "TheScripts.h"
#include "src/weapons/Weapon.h"
#include "src/core/Pickups.h"
#include "src/vehicles/CarjackRecovery.h"

namespace revcs {

namespace {

void bindAnimation(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& archive = host.archive;
    auto& playerAnimation = host.playerAnimation;
    auto& pedestrianAnimation = host.pedestrianAnimation;
    auto& playerBlend = host.playerBlend;
    auto& pedestrianBlends = host.pedestrianBlends;
    auto& missionBlends = host.missionBlends;

    environment.animationGroupLoaded = [&playerAnimation, &pedestrianAnimation](int32_t group) {
        return playerAnimation.hasAnimationGroup(group) && pedestrianAnimation.hasAnimationGroup(group);
    };
    environment.ensureAnimationGroup = [&environment, &archive, &playerAnimation, &pedestrianAnimation](
        int32_t group, std::string& error) {
        if (!playerAnimation.loadAnimationGroup(archive, group, error) ||
            !pedestrianAnimation.loadAnimationGroup(archive, group, error)) return false;
        environment.requestedAnimationGroups.insert(group);
        return true;
    };
    environment.animationAssociationFlags = [&playerAnimation](int32_t group, int32_t animation, uint16_t& flags) {
        return playerAnimation.retailAnimationAssociationFlags(animation, group, flags);
    };
    environment.animationBankAvailable = [&playerAnimation, &pedestrianAnimation](const std::string& bank) {
        return playerAnimation.knowsAnimationBank(bank) && pedestrianAnimation.knowsAnimationBank(bank);
    };
    environment.animationBankLoaded = [&playerAnimation, &pedestrianAnimation](const std::string& bank) {
        return playerAnimation.hasAnimationBank(bank) && pedestrianAnimation.hasAnimationBank(bank);
    };
    environment.animationRemovalDeferred = [&environment, &archive, &playerAnimation, &pedestrianAnimation](
        const std::string& bank) {
        const auto& world = environment;
        bool pending = world.requestedAnimationBanks.count(bank) != 0;
        for (int32_t group : world.requestedAnimationGroups) {
            pending |= playerAnimation.animationGroupBank(group) == bank;
        }
        const bool loaded = playerAnimation.hasAnimationBank(bank) ||
            pedestrianAnimation.hasAnimationBank(bank);
        return (pending || loaded) && PendingModelNeedsAnimation(archive,
            world.requestedModels, world.residentModels, bank);
    };
    environment.removeAnimationBank = [&environment, &playerAnimation, &pedestrianAnimation,
        &playerBlend, &pedestrianBlends, &missionBlends](
        const std::string& bank) {
        auto& world = environment;
        auto& groups = world.requestedAnimationGroups;
        for (auto iterator = groups.begin(); iterator != groups.end();) {
            if (playerAnimation.animationGroupBank(*iterator) == bank) {
                iterator = groups.erase(iterator);
            } else {
                ++iterator;
            }
        }
        for (auto iterator = world.pedAnimationRequests.begin(); iterator != world.pedAnimationRequests.end();) {
            if (playerAnimation.animationGroupBank(iterator->second.animationGroup) == bank) {
                iterator = world.pedAnimationRequests.erase(iterator);
            } else {
                ++iterator;
            }
        }
        for (auto& character : world.missionCharacters) {
            if (pedestrianAnimation.animationGroupBank(character.second.animationGroup) == bank) {
                character.second.animationId = -1;
                missionBlends.erase(character.first);
            }
        }
        playerAnimation.removeAnimationBank(bank);
        pedestrianAnimation.removeAnimationBank(bank);
        playerBlend.boneFrames.clear();
        for (auto& blend : pedestrianBlends) {
            blend.boneFrames.clear();
        }
    };
    environment.animationDuration = [&playerAnimation](int32_t group, int32_t animation) {
        return playerAnimation.retailAnimationDuration(animation, group);
    };
    environment.weaponAnimationDuration = [&pedestrianAnimation](int32_t group, int32_t animation) {
        return pedestrianAnimation.weaponAnimationDuration(group, animation);
    };
    environment.animationLoops = [&playerAnimation](int32_t group, int32_t animation) {
        return playerAnimation.retailAnimationLoops(animation, group);
    };
    environment.animationMovementSpeed = [&pedestrianAnimation](int32_t group, int32_t movement) {
        std::string error;
        if (movement < 0 || movement > 2 || !pedestrianAnimation.selectLocomotionGroup(group, error)) return 0.0f;
        const auto motion = movement == 2 ? ePedMotion::Sprint :
            movement == 1 ? ePedMotion::Run : ePedMotion::Walk;
        return pedestrianAnimation.locomotionSpeed(motion);
    };
}

void bindCharacters(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& runtime = host.runtime;
    auto& archive = host.archive;
    auto& vehicles = host.vehicles;

    environment.nativePedStat = [&archive](int32_t model, int32_t index,
        std::array<float, 4>& parameters, std::array<uint8_t, 5>& personality) {
        if (model < 0 || index < -1) return false;
        const auto stats = DecodePedStats(archive.unpackedBytes(), uint32_t(model),
            true, index);
        if (!stats.valid) return false;
        parameters = {stats.fleeDistance, stats.headingChangeRate, stats.attackStrength, stats.defendWeakness};
        personality = {stats.fear, stats.temper, stats.lawfulness, stats.view, uint8_t(stats.flags)};
        return true;
    };
    environment.characterColorSetCount = [&environment, &archive](int32_t handle, bool script) -> int32_t {
        const auto found = environment.missionCharacters.find(handle);
        if (found == environment.missionCharacters.end()) return -1;
        const auto colors = DecodePedClothing(archive.unpackedBytes(),
            uint32_t(found->second.model), true);
        return colors.valid ? int32_t(script ? colors.scriptCount : colors.regularCount) : -1;
    };
    environment.characterColorSet = [&environment, &archive](int32_t handle, bool script, int32_t index,
        std::array<uint32_t, 6>& result) {
        const auto found = environment.missionCharacters.find(handle);
        if (found == environment.missionCharacters.end()) return false;
        const auto colors = DecodePedClothing(archive.unpackedBytes(),
            uint32_t(found->second.model), true);
        if (!colors.valid || index < 0) return false;
        if (!colors.regularCount && (index == 0 || (script && index < colors.scriptCount))) {
            result.fill(UINT32_MAX);
            return true;
        }
        const auto& sets = script ? colors.scripted : colors.regular;
        if (size_t(index) >= sets.size()) return false;
        result = sets[size_t(index)];
        return true;
    };
    environment.characterTouchingVehicle = [&runtime, &archive, &vehicles](int32_t character, int32_t vehicle) {
        return CharacterTouchesVehicle(runtime, archive.nativeWorld(),
            vehicles, character, vehicle);
    };
    environment.characterReactionOwned = [&environment, &runtime](int32_t handle) {
        const auto fall = environment.vcsPedFalls.find(handle);
        if (fall != environment.vcsPedFalls.end() &&
            VehicleFallSupported(fall->second, true)) return true;
        if (MissionBulletReactionOwnsMovement(runtime, handle) ||
            MissionMeleeOwnsMovement(runtime, handle)) return true;
        const auto found = environment.missionCharacters.find(handle);
        return found != environment.missionCharacters.end() && PlayerReactionHoldsTarget(
            runtime.playerReaction, eReactionTargetKind::Mission, handle, uint32_t(found->second.model));
    };
    environment.characterPairedAction = [&runtime](int32_t handle) {
        const auto& reaction = runtime.playerReaction;
        return handle == 0 && reaction.holding() && reaction.target.kind != eReactionTargetKind::None;
    };
    environment.characterReceivingPairedAction = [&environment, &runtime](int32_t handle) {
        const auto& reaction = runtime.playerReaction;
        const auto found = environment.missionCharacters.find(handle);
        if (found == environment.missionCharacters.end()) return false;
        if (PlayerReactionHoldsTarget(reaction, eReactionTargetKind::Mission,
                handle, uint32_t(found->second.model))) return true;
        return reaction.holding() && reaction.target.kind == eReactionTargetKind::Ambient &&
            reaction.target.model == uint32_t(found->second.model) && reaction.target.handle >= 0 &&
            size_t(reaction.target.handle) < runtime.pedestrians.size() &&
            runtime.pedestrians[size_t(reaction.target.handle)].scriptHandle == handle;
    };
    environment.moveMissionCharacter = [&runtime, &archive](int32_t handle,
        const std::array<float, 3>& desired, std::array<float, 3>& result) {
        return MoveMissionPedestrian(runtime, archive.nativeWorld(),
            handle, desired, result);
    };
}

void bindMission(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& runtime = host.runtime;
    auto& archive = host.archive;
    auto& mission = host.mission;
    auto& program = host.program;
    auto& vehicles = host.vehicles;
    auto& missionAssets = host.missionAssets;

    environment.activeMissionScriptName = [&mission, &program] {
        return program.activeMissionName(mission);
    };
    environment.startKillFrenzy = [&runtime](const std::string& text, int32_t weapon, int32_t time,
        int32_t kills, const std::array<int32_t, 4>& models, bool completed, bool headshots, std::string& error) {
        return StartKillFrenzy(runtime, text, weapon, time, kills, models,
            completed, headshots, false, error);
    };
    environment.anyPickupInSphere = [&environment, &runtime](const std::array<float, 3>& point, float radius) {
        return AnyPickupInSphere(environment, runtime, point, radius);
    };
    environment.pickupWeaponInSphere = [&environment, &runtime, &archive, &missionAssets](
        const std::array<float, 3>& point,
        float radius, int32_t& weapon) {
        const auto resident = [&missionAssets, &runtime](int32_t model) {
            if (missionAssets.count(model)) {
                return true;
            }
            return std::any_of(runtime.weapons.begin(), runtime.weapons.end(),
                [model](const auto& definition) { return definition.modelId == model; });
        };
        return FindPickupWeapon(environment, runtime,
            archive.unpackedBytes(), point, radius, resident, weapon);
    };
    environment.deadCharacterPickupPosition = [&runtime, &archive, &vehicles](
        int32_t handle, std::array<float, 3>& result) {
        return FindDeadCharacterPickupPosition(runtime,
            archive.nativeWorld(), vehicles, handle, result);
    };
    environment.sniperBulletInArea = [&runtime](const std::array<float, 6>& bounds) {
        return SniperBulletInArea(runtime, bounds);
    };
    environment.scriptEmitterAvailable = [&archive](uint16_t subtype) {
        return ScriptEmitterAvailable(archive.unpackedBytes(), subtype, true);
    };
    environment.switchDollarParticles = [&runtime](bool) { ResetDollarParticles(runtime); };
    environment.createDollarParticles = [&runtime](
        uint8_t count, const CScriptWorld::ScriptParticle& particle,
        std::string& error) {
        return CreateDollarParticles(runtime, count, particle, error);
    };
    runtime.readNativeParticleDescriptor = [&archive](int32_t type, CNativeParticleDescriptor& descriptor) {
        return ReadNativeParticleDescriptor(archive.unpackedBytes(), type, descriptor);
    };
}

void bindCity(const ScriptHost& host) {
    auto& environment = host.environment;
    auto& runtime = host.runtime;
    auto& archive = host.archive;
    auto& vehicles = host.vehicles;
    auto& pedestrians = host.pedestrians;

    auto& cutscene = host.cutscene;
    environment.scriptState.objectAttachmentMatrix = [&environment, &archive, &cutscene](
        int32_t handle, int32_t bone,
        const std::string& component, std::array<float, 16>& matrix) {
        return cutscene.actorAttachmentMatrix(archive, environment,
            handle, bone, component, matrix);
    };
    environment.scriptState.suspendWanted = [&runtime] { SuspendGarageWanted(runtime); };
    environment.findPayphone = [&archive](const std::array<float, 2>& target, const std::set<uint64_t>& claimed,
        uint64_t& worldKey, std::array<float, 3>& position) {
        uint32_t model = 0;
        if (!archive.findModelIdByName("phonebooth1", model)) return false;
        float nearest = 100.0f;
        bool found = false;
        const auto& instances = archive.nativeWorld().instances;
        for (auto item = instances.rbegin(); item != instances.rend(); ++item) {
            const auto& instance = *item;
            if (instance.poolHeader != 0x24u || instance.modelId != model) continue;
            const uint64_t key = (uint64_t(instance.poolHeader)<<32)|instance.poolIndex;
            if (claimed.count(key)) continue;
            const float distance = std::hypot(instance.matrix[12]-target[0], instance.matrix[13]-target[1]);
            if (distance >= nearest) continue;
            nearest = distance;
            worldKey = key;
            position = {instance.matrix[12], instance.matrix[13], instance.matrix[14]};
            found = true;
        }
        return found;
    };
    environment.vcsWeatherDtz = &archive.unpackedBytes();
    environment.vcsWeatherPsp = archive.isPsp();
    environment.scriptEntityModelMatrix = [&environment, &archive](
        int32_t handle, int32_t& model, std::array<float, 16>& matrix) {
        return ResolveScriptEntityModelMatrix(environment,
            archive.nativeWorld(), handle, model, matrix);
    };
    environment.modelScriptEffects = [&archive](
        int32_t model, std::vector<CModelScriptEffect>& effects) {
        std::string error;
        return DecodeVcsModelScriptEffects(archive.unpackedBytes(), model, effects, error);
    };
    environment.streamingBacklogged = [&environment, &archive](bool& value, std::string& error) {
        return VcsScriptStreamingBacklogged(archive.unpackedBytes(),
            environment, false, value, error);
    };
    environment.nativeRopeDefinition = [&archive](int32_t type, float& length, int32_t& model) {
        return NativeRopeDefinition(archive.unpackedBytes(), type, length, model);
    };
    environment.nativeVehicleNameKey = [&archive](int32_t model) {
        return VcsVehicleNameKey(archive.unpackedBytes(), model);
    };
    environment.updateVcsGarageDoors = [&environment, &archive](std::string& error) {
        return UpdateVcsGarageDoors(environment, archive.unpackedBytes(),
            archive.nativeWorld(), error);
    };
    environment.nativeVehicleCameraSeat = [&archive](int32_t model, std::array<float, 3>& seat) {
        return ReadVcsRemoteCameraSeat(archive.unpackedBytes(), model, seat);
    };
    environment.initializeCharacterAppearance = [&environment, &archive](
        CScriptWorld::Character& character, std::string& error) {
        return InitializeVcsPedAppearance(
            environment, character, archive.unpackedBytes(), error);
    };
    environment.garageImportModel = [&environment](int32_t type, int32_t index) -> int32_t {
        // # Negative IDs refer to models named in MAIN.SCM.
        static constexpr std::array<int32_t, 16> models{
            -965, 229, 232, -941, 201, -942, -944, -949, -953, 212, 211, 270, 175, 209, -967, 200
        };
        if (type != 6 || index < 0 || size_t(index) >= models.size()) return -1;
        const int32_t model = models[size_t(index)];
        if (model < 0 && environment.resolveObjectModel) return environment.resolveObjectModel(model);
        return model;
    };
    environment.fireHunterGun = [&runtime, &archive, &vehicles, &pedestrians](int32_t handle, std::string& error) {
        constexpr uint32_t weapon = 37;
        constexpr uint32_t recordSize = 0x70;
        CWeaponDefinition cannon;
        cannon.nativeId = weapon;
        cannon.fireType = 1;
        cannon.range = 0;
        cannon.damage = 0;
        const auto& bytes = archive.unpackedBytes();
        for (const auto& block : archive.dataBlocks()) {
            if (block.parser != "vcs-weapon-0x70-records" || block.rowSize != recordSize || block.rowCount <= weapon)
                continue;
            const uint64_t row = uint64_t(block.offset) + weapon * recordSize;
            if (row + recordSize > bytes.size()) continue;
            int32_t damage = 0;
            std::memcpy(&cannon.range, bytes.data() + size_t(row) + 8, 4);
            std::memcpy(&damage, bytes.data() + size_t(row) + 0x18, 4);
            cannon.damage = float(damage);
            break;
        }
        return FireHunterGun(runtime, archive.nativeWorld(), vehicles, pedestrians, handle, error, &cannon);
    };
}

}

void bindScriptHost(const ScriptHost& host) {
    auto& runtime = host.runtime;
    runtime.missionEnvironment = &host.environment;
    BindAmbientCharacterCallbacks(runtime, host.pedestrians);
    bindWorldCommands(host);
    bindAnimation(host);
    bindCharacters(host);
    bindVehicleCommands(host);
    bindMission(host);
    bindCity(host);
}

}
