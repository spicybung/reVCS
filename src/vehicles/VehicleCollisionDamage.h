// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace VcsVehicleCollisionDamage {

inline bool fragileVehicle(bool vcs, int model) {
    return model == -972 || model == -971;
}

inline float impulseThreshold(bool bike, bool vcs, int model) {
    return !bike && fragileVehicle(vcs, model) ? 1.0f : 25.0f;
}

// # Use the force of the impact. PS2 136E28, 137718, 336590.
inline float collisionDamage(float impulse, float handlingDamage, bool bike, bool vcs,
    int model, bool playerAttacker) {
    const bool fragile = !bike && fragileVehicle(vcs, model);
    const float threshold = impulseThreshold(bike, vcs, model);
    if (!std::isfinite(impulse) || impulse <= threshold ||
        !std::isfinite(handlingDamage) || handlingDamage <= 0.0f) return 0.0f;

    float loss = (impulse - threshold) * handlingDamage;
    if (!bike) {
        loss *= 0.6f;
        if (fragile) loss *= 30.0f;
        if (playerAttacker && model == (-958)) loss *= 7.0f;
    }
    return loss;
}

inline float healthLoss(float impulse, float handlingDamage, bool bike, bool vcs,
    int model, bool playerVictim, bool playerAttacker, bool strong) {
    const float loss=collisionDamage(impulse,handlingDamage,bike,vcs,model,playerAttacker);
    if (playerVictim) return loss * (strong ? 1.0f / 6.0f : 0.5f);
    if (strong) return loss / 12.0f;
    return loss * (playerAttacker ? 2.0f / 3.0f : 0.25f);
}

inline float remainingHealth(float health, float loss, bool bike) {
    if (!(loss > 0) || !(health > 0)) return health;
    const float after = health - loss;
    // # Automobiles stay burning when a collision alone would exhaust integer health. Bikes keep one point on their first crossing of that threshold.
    if (bike && health > 1.0f && after <= 1.0f) return 1.0f;
    if (!bike && health >= 1.0f && after <= 0.0f) return 1.0f;
    return std::max(0.0f, after);
}

inline bool applyPart(uint8_t piece, float impulse, bool vcs,
    std::array<uint8_t,6>& doors, std::array<uint8_t,7>& panels,
    std::array<uint8_t,4>& lights) {
    if (!std::isfinite(impulse) || impulse <= 0.0f) return false;
    const float scaled = impulse * (1.5f);
    const auto advancePanel = [scaled](uint8_t& state, float coefficient) {
        if (scaled * coefficient <= 150.0f || state >= 3) return false;
        ++state;
        return true;
    };
    const auto advanceDoor = [scaled](uint8_t& state, float coefficient) {
        if (scaled * coefficient <= 150.0f || state == 3 || state > 4) return false;
        switch (state) {
        case 0: state = 1; break;
        case 1: state = 4; break;
        default: state = 3; break;
        }
        return true;
    };
    if (piece == 1) return advanceDoor(doors[0], 1.4f);
    if (piece == 2) return advanceDoor(doors[1], 2.5f);
    if (piece == 3 || piece == 4) {
        const unsigned end = piece - 3;
        auto& bumper = panels[5 + end];
        bool changed = advancePanel(bumper, 2.5f);
        if (bumper == 3) changed |= advanceDoor(doors[end], end == 0 ? 1.4f : 2.5f);
        return changed;
    }
    if (piece >= 5 && piece <= 8) return advanceDoor(doors[piece - 3], 3.2f);
    if (piece >= 9 && piece <= 12) {
        const unsigned corner = piece - 9;
        if (scaled * 2.8f <= 150.0f) return false;
        const bool changed = advancePanel(panels[corner], 2.8f) || lights[corner] == 0;
        lights[corner] = 1;
        return changed;
    }
    if (piece == 17) return advancePanel(panels[4], 2.8f * 0.6f);
    return false;
}

}
