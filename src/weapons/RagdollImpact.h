// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/Dismemberment.h"
#include "src/peds/Ragdoll.h"
#include <cmath>

inline void QueueCombatImpact(VcsRagdoll::State& state,
    const CVector& victim, const CVector* source,
    float heading, uint8_t sector, uint8_t piece, float damage, bool melee, bool fatal,
    const CVector* contact = nullptr) {
    CVector direction{};
    if (source) {
        const auto& target = contact ? *contact : victim;
        direction = {target.x-source->x, target.y-source->y, contact ? target.z-source->z : 0.f};
    }
    // # Replicated damage can carry only a shooter quadrant relative to the victim.
    if (!(std::hypot(direction.x,direction.y,direction.z) > .0001f)) {
        const float angle = (heading + 90.f * sector) * .01745329252f;
        direction = {-std::cos(angle), -std::sin(angle), 0.f};
    }
    const uint32_t tag = piece >= 2 && piece <= 6 ?
        VcsDismemberment::PartBoneTags[piece-2] : 3u;
    VcsRagdoll::queueImpact(state,true,direction,damage,melee,fatal,tag);
}
