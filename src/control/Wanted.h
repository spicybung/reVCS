// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/peds/ServiceRoles.h"
#include "src/core/WantedRulesDispatch.h"
#include "src/streaming/World.h"
#include <algorithm>
#include <cstdint>
#include <vector>

inline CPoliceBudget PoliceBudget(int wanted, bool vcs = true) {
    return GetWantedRules(vcs).policeBudget(wanted);
}

inline eServiceRole WantedPoliceRole(int wanted) {
    return wanted == 4   ? eServiceRole::Swat
           : wanted == 5 ? eServiceRole::Fbi
           : wanted == 6 ? eServiceRole::Army
                         : eServiceRole::Police;
}
inline uint8_t PoliceWeaponAccuracy(eServiceRole role) {
    switch (role) {
    case eServiceRole::Swat:
        return 85;
    case eServiceRole::Fbi:
    case eServiceRole::Vice:
        return 95;
    case eServiceRole::Army:
        return 100;
    default:
        return 75;
    }
}
struct CGame;
struct CPed;
CVector PoliceInstantHitEnd(CGame& runtime, const CPed& officer, const CVector& origin, const CVector& target,
                            float range, bool playerTarget, float spreadScale);
bool PoliceIgnorePlayer(const CGame& runtime);
bool PoliceOfficerInControl(const CGame& runtime, const CPed& officer);
bool PoliceReloadPose(const CPed& officer);
bool PoliceLineOfSight(const CGame& runtime, const CWorld& world, const CVector& origin, const CVector& target,
                       int ignoredVehicle = -1, int targetVehicle = -1);
bool PoliceOfficerCanArrest(const CGame& runtime, size_t officerIndex);
void InitializePoliceLoadout(const CGame& runtime, CPed& officer);
void ChoosePolicePursuitWeapon(const CGame& runtime, CPed& officer);
void UpdatePoliceVehicleRoutine(CGame& runtime, const CWorld* world, const std::vector<CTrafficActor>& cars,
                                std::vector<CTrafficActor>& pedestrians, size_t index, const CVector& player,
                                float seconds, bool controlled);
bool PolicePresence(const CGame& runtime, const std::vector<CTrafficActor>& pedestrians,
                    const CVector& position, float radius);
void UpdatePoliceCrime(CGame& runtime, const CWorld& world, const std::vector<CTrafficActor>& pedestrians,
                       const CVector& player, float seconds);
void DispatchPolice(CGame& runtime, const CWorld& world, std::vector<CTrafficActor>& pedestrians,
                    const CVector& player, float cameraYaw, float seconds);
