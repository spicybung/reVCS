// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/core/PsychicControls.h"
#include <cstdint>
#include <string>
#include <vector>

enum class ePsychicTargetKind : uint8_t {
    None, AmbientPed, MissionPed, Vehicle, Object
};

struct CPsychicTarget {
    ePsychicTargetKind kind = ePsychicTargetKind::None;
    int32_t handle = -1, model = -1;
    uint64_t identity = 0;
    CVector point{};
    float radius = .4f;
    bool valid() const { return kind != ePsychicTargetKind::None && handle >= 0; }
};

struct CPsychicState {
    CPsychicTarget focused, held;
    ePsychicMode previousMode = ePsychicMode::None;
    CVector desired{}, previousDesired{}, releaseVelocity{};
    CVector previousPlayerPosition{};
    float distance = 8, motionSpeed = 0, actionCooldown = 0, strainClock = 0;
    float initializationWait = 0;
    int32_t area = 0;
    uint32_t life = 0;
    bool holding = false, observed = false, objectGravity = true;
    std::string status;
};

struct CGame;
bool PsychicInputConsumesCombat(const CGame& runtime);
void AdvancePsychicPowers(CGame& runtime,
    const CWorld& world,
    std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& vehicles,
    const CPsychicInput& input, float seconds);
void ReleasePsychicTarget(CGame& runtime);

