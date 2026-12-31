// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "Game.h"
#include "src/weapons/Weapon.h"
#include <cctype>
#include <cstring>
#include <limits>

inline std::string PickupModelName(std::string name) {
    const auto slash=name.find_last_of("/\\");if(slash!=std::string::npos)name.erase(0,slash+1);
    const auto dot=name.find('.');if(dot!=std::string::npos)name.resize(dot);
    for(char& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

inline void RemoveAdrenalinePickup(CGame& runtime) {
    if(!runtime.missionEnvironment||runtime.adrenaline.pickupHandle<0)return;
    for(auto& pickup:runtime.missionEnvironment->pickups) {
        if(pickup.handle!=runtime.adrenaline.pickupHandle)continue;
        pickup.removed=true;
        pickup.unavailable=true;
        pickup.respawnAt=0;
        break;
    }
}

inline bool PlaceAdrenalinePickup(CGame& runtime,int32_t model,
    const CVector& position,std::string& error) {
    error.clear();
    auto* world=runtime.missionEnvironment;
    if(!world||!runtime.adrenaline.enabled||model<0||
        !std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z)) {
        error="Enable VCS adrenaline and load its native model before placing a pickup.";
        return false;
    }
    auto found=std::find_if(world->pickups.begin(),world->pickups.end(),
        [&](const auto& pickup){return pickup.handle==runtime.adrenaline.pickupHandle;});
    if(found==world->pickups.end()) {
        if(world->nextPickupHandle<=0||world->nextPickupHandle==INT32_MAX||world->pickups.size()>=4096) {
            error="The pickup pool is full.";
            return false;
        }
        CScriptWorld::Pickup pickup;
        pickup.handle=world->nextPickupHandle++;
        world->pickups.push_back(std::move(pickup));
        found=world->pickups.end()-1;
        runtime.adrenaline.pickupHandle=found->handle;
    }
    // # One optional host-owned slot; repeated placement moves that slot.
    const int32_t handle=found->handle;
    *found={};
    found->handle=handle;
    found->model=model;
    found->type=3;
    found->x=position.x;found->y=position.y;found->z=position.z;
    found->area=world->area;
    auto& events=world->collectedPickupHandles;
    events.erase(std::remove(events.begin(),events.end(),handle),events.end());
    return true;
}
inline bool NativePickupWeaponId(const std::vector<uint8_t>& bytes,
    int32_t model, int32_t& result, bool vcs = true) {
    const auto word = [&](size_t offset) {
        uint32_t value = 0;
        if (offset <= bytes.size() && bytes.size() - offset >= sizeof(value)) {
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
        }
        return value;
    };
    if (model == -1) {
        result = 0;
        return true;
    }
    if (bytes.size() < 0x40 || model < 0 || uint32_t(model) >= word(0x38)) {
        return false;
    }
    const uint32_t table = word(0x3C);
    if (!table || uint64_t(table) + (uint64_t(uint32_t(model)) + 1) * 4 > bytes.size()) {
        return false;
    }
    const uint32_t info = word(size_t(table) + size_t(model) * 4);
    const uint32_t weaponOffset = 0x3C;
    if (!info || uint64_t(info) + weaponOffset + 4 > bytes.size() || (bytes[info + 0x10] != 4)) {
        return false;
    }
    result = int32_t(word(size_t(info) + weaponOffset));
    return true;
}

inline float PickupEeFloat(double value) {
    const double maximum = std::numeric_limits<float>::max();
    value = std::clamp(value, -maximum, maximum);
    float result = float(value);
    if ((value > 0 && double(result) > value) || (value < 0 && double(result) < value))
        result = std::nextafter(result, 0.0f);
    if (std::fpclassify(result) == FP_SUBNORMAL) return std::copysign(0.0f, result);
    return result;
}

inline bool PickupWithinSphere(const std::array<float,3>& point, float radius,
    float x, float y, float z) {
    const float dx = PickupEeFloat(double(x) - point[0]);
    const float dy = PickupEeFloat(double(y) - point[1]);
    const float dz = PickupEeFloat(double(z) - point[2]);
    const float xx = PickupEeFloat(double(dx) * dx);
    const float yy = PickupEeFloat(double(dy) * dy);
    const float zz = PickupEeFloat(double(dz) * dz);
    const float sum = PickupEeFloat(double(PickupEeFloat(double(xx) + yy)) + zz);
    return PickupEeFloat(std::sqrt(double(sum))) < radius;
}

inline bool AnyPickupInSphere(const CScriptWorld& environment,
    const CGame& runtime, const std::array<float,3>& point, float radius) {
    for (const auto& pickup : environment.pickups) {
        if (!pickup.removed && pickup.type != 0 &&
            PickupWithinSphere(point, radius, pickup.x, pickup.y, pickup.z)) return true;
    }
    for (const auto& pickup : runtime.pickups) {
        if (pickup.ammunition > 0 && PickupWithinSphere(point, radius,
                pickup.position.x, pickup.position.y, pickup.position.z)) return true;
    }
    return false;
}

template<class Resident>
bool FindPickupWeapon(CScriptWorld& environment,
    const CGame& runtime, const std::vector<uint8_t>& game,
    const std::array<float,3>& point, float radius, Resident resident, int32_t& result) {
    result = -1;
    const bool vcs = runtime.crime.vcs;
    const auto within = [&](float x, float y, float z) {
        return PickupWithinSphere(point, radius, x, y, z);
    };
    for (auto& pickup : environment.pickups) {
        if (pickup.removed || pickup.type == 0) continue;
        if ((pickup.type != 4) || pickup.unavailable ||
            pickup.area != runtime.visibleArea || !resident(pickup.model) ||
            !within(pickup.x, pickup.y, pickup.z)) {
            continue;
        }
        return NativePickupWeaponId(game, pickup.model, result, vcs);
    }
    if (runtime.pickupsEnabled) {
        for (const auto& pickup : runtime.pickups) {
            if ((pickup.randomlyGenerated) || pickup.respawn > 0 || pickup.ammunition <= 0 ||
                pickup.weapon >= runtime.weapons.size() ||
                !within(pickup.position.x, pickup.position.y, pickup.position.z)) {
                continue;
            }
            const int32_t model = runtime.weapons[pickup.weapon].modelId;
            if (resident(model)) {
                return NativePickupWeaponId(game, model, result, vcs);
            }
        }
    }
    return true;
}

inline void RememberPickupCollection(CScriptWorld& environment,
    CScriptWorld::Pickup& pickup) {
    auto& events = environment.collectedPickupHandles;
    if (events.size() >= 20) {
        const int32_t discarded = events.front();
        events.pop_front();
        for (auto& previous : environment.pickups) {
            if (previous.handle == discarded) previous.collected = false;
        }
    }
    events.push_back(pickup.handle);
    pickup.collected = true;
}

template<class ModelName>
void UpdateMissionPickups(CScriptWorld& environment,
    CGame& runtime, ModelName modelName, bool vcs = false, int32_t safehouseShirt = -1) {
    for (auto& pickup : environment.pickups) {
        if (pickup.removed || pickup.type == 0) continue;
        const uint32_t now = environment.gameMilliseconds;
        if (pickup.expiresAt && (int32_t(now - pickup.expiresAt) >= 0)) {
            pickup.unavailable = true;
            continue;
        }
        const float dx = pickup.x - environment.x;
        const float dy = pickup.y - environment.y;
        const float dz = pickup.z - environment.z;
        const float planarDistance = dx * dx + dy * dy;
        if (pickup.unavailable) {
            const bool elapsed = pickup.respawnAt && (int32_t(now - pickup.respawnAt) >= 0);
            if (!elapsed || planarDistance <= 100.0f) continue;
            pickup.unavailable = false;
            pickup.respawnAt = 0;
        }
        const bool touching = planarDistance < (1.69f) &&
            (std::fabs(dz) <= 2.0f);
        if (runtime.health <= 0 ||
            !environment.control || environment.cutscene.playing || !touching) {
            continue;
        }
        const std::string name = PickupModelName(pickup.modelNameOverride.empty() ?
            modelName(pickup.model) : pickup.modelNameOverride);
        if (!runtime.extendedAndSaFeatures && pickup.handle == safehouseShirt &&
            pickup.type == 3 && name == "clothesp") continue;
        const bool bribe = name == "bribe";
        if (runtime.occupiedVehicle >= 0 && !bribe) continue;
        if (pickup.type != 2 && pickup.type != 3 && pickup.type != 4 && pickup.type != 5 &&
            pickup.type != 8 && pickup.type != 11) continue;
        bool taken = false;
        if (name == "health" && runtime.health < runtime.maximumHealth()) {
            runtime.health = runtime.maximumHealth();
            taken = true;
        } else if (name == "bodyarmour" && (runtime.armour < runtime.maximumArmour())) {
            runtime.armour = runtime.maximumArmour();
            taken = true;
        } else if (bribe && runtime.wanted > 0) {
            --runtime.wanted;
            runtime.crime.synchronize(runtime.wanted);
            taken = true;
        } else if (name == "adrenaline") {
            std::string error;
            taken = ActivateAdrenaline(runtime, vcs, error);
        } else if (name == "pickupsave" || name == "info") {
            taken = true;
        } else if (pickup.type == 8) {
            runtime.money = int(std::clamp<int64_t>(int64_t(runtime.money) + pickup.ammunition, 0, INT32_MAX));
            taken = true;
        } else {
            bool weaponPickup = false;
            for (size_t index = 1; index < runtime.weapons.size(); ++index) {
                const auto& weapon = runtime.weapons[index];
                if (weapon.modelId != pickup.model && (name.empty() ||
                    PickupModelName(modelName(weapon.modelId)) != name)) continue;
                weaponPickup = true;
                const int32_t ammunition = pickup.ammunition != 0 ? pickup.ammunition : std::max(1, weapon.clipSize * 3);
                taken = GiveWeapon(runtime, index, ammunition);
                break;
            }
            if (pickup.type == 3 && !weaponPickup && !name.empty() &&
                name != "health" && name != "bodyarmour" && name != "bribe") {
                taken = true;
            }
        }
        if (!taken) continue;
        RememberPickupCollection(environment, pickup);
        pickup.unavailable = true;
        if (pickup.type == 2) pickup.respawnAt = now + 30000u;
        else if (pickup.type == 11)
            pickup.respawnAt = now + (bribe ? 300000u : 720000u);
        CSoundEvent played(eSound::WeaponPickup);
        played.position = {pickup.x, pickup.y, pickup.z};
        played.positioned = false;
        runtime.soundEvents.push_back(played);
    }
    environment.health = runtime.health;
    environment.armour = runtime.armour;
    environment.money = runtime.money;
    environment.wanted = runtime.wanted;
}
