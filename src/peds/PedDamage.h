// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

struct CPedDamageResult {
    float health = 0, armour = 0;
    float applied = 0, absorbed = 0;
    bool accepted = false, fatal = false;
};

inline constexpr int32_t DrowningAnimationId = 152;

struct CDeathAssociation {
    int32_t animation = -1;
    float blendRate = 4, speed = 1;
};

inline int32_t NativeDrowningWeapon(bool vcs) { return 46; }
inline int32_t NativeFallWeapon(bool vcs) { return 47; }
inline int32_t NativeExplosionWeapon(bool vcs) { return 44; }
inline int32_t NativeRunoverWeapon(bool vcs) { return 43; }
inline int32_t NativeRammedWeapon(bool vcs) { return 42; }
inline bool NativeDeathAnimation(bool vcs,int32_t animation) {
    return (animation>=(16)&&animation<=(31))||
        animation==(40)||animation==(42)||animation==DrowningAnimationId||
        (animation==121);
}

inline bool NativeDamageBypassesArmour(bool vcs, int32_t weapon) {
    return weapon == NativeDrowningWeapon(vcs) || weapon == NativeFallWeapon(vcs);
}

inline uint8_t NativePedDamageProof(bool vcs,int32_t weapon,uint8_t fallback=0) {
    if(weapon<0)return fallback;
    if(weapon<=11)return 16;
    {
        if(weapon==19||(weapon>=21&&weapon<=31)||weapon==34||weapon==35||weapon==45)return 1;
        if(weapon==33)return 2;
        if(weapon==12||weapon==15||weapon==17||weapon==18||weapon==32||weapon==44)return 4;
        if(weapon==42||weapon==43||weapon==47)return 8;
    }
    return 0;
}

inline CPedDamageResult ApplyNativePedDamage(float health, float armour,
    float amount, bool player, float defendWeakness, bool bypassArmour, bool forceFatal = false) {
    CPedDamageResult result{health, armour};
    if (!std::isfinite(health) || !std::isfinite(armour) || !std::isfinite(amount) ||
        !std::isfinite(defendWeakness) || health <= 0 || armour < 0 || amount <= 0 || defendWeakness < 0)
        return result;
    result.applied = amount * (player ? .33f : defendWeakness);
    if (!std::isfinite(result.applied)) return result;
    result.accepted = true;
    result.absorbed = bypassArmour ? 0.0f : std::min(armour, result.applied);
    result.armour -= result.absorbed;
    result.health -= result.applied - result.absorbed;
    result.fatal = forceFatal || result.health <= 1.0f;
    if (result.fatal) result.health = 0;
    return result;
}

inline bool NativePedCriticalRoll(bool vcs, int32_t weapon, bool enabled,
    bool player, uint32_t random) {
    if (!enabled || player) return false;
    {
        if (weapon >= 28 && weapon <= 31) return true;
        if (weapon == 19 || (weapon >= 21 && weapon <= 27) || weapon == 35 || weapon == 45)
            return (random & (weapon == 21 ? 7u : 15u)) == 0;
    }
    return false;
}

inline bool NativePedCriticalNeedsRandom(bool vcs, int32_t weapon) {
    return weapon == 19 || (weapon >= 21 && weapon <= 27) || weapon == 35 || weapon == 45;
}

inline CDeathAssociation NativeDeathAssociation(bool vcs, uint8_t kind,
    int32_t weapon, uint8_t piece = 0, uint8_t direction = 0, bool critical = false) {
    CDeathAssociation result;
    result.animation = 16;
    if (weapon == NativeDrowningWeapon(vcs)) {
        result.animation = DrowningAnimationId;
        return result;
    }
    if (critical && piece > 0 && piece <= 6) {
        result.animation = (20) + (piece == 6 ? 0 : piece);
        return result;
    }
    if (kind == 16 || kind == 4 || kind == 8 || weapon == (21) ||
        weapon == NativeFallWeapon(vcs))
        result.animation = (28) + std::min<uint8_t>(direction, 3);
    return result;
}

inline uint8_t NativeHitDirection(float heading, float sourceX, float sourceY) {
    if (!std::isfinite(heading) || !std::isfinite(sourceX) || !std::isfinite(sourceY) ||
        std::hypot(sourceX, sourceY) < .00001f) return 0;
    const float angle = std::remainder(std::atan2(sourceY, sourceX) * 57.29577951308232f - heading, 360.0f);
    if (angle >= -45 && angle < 45) return 0;
    if (angle >= 45 && angle < 135) return 1;
    if (angle >= 135 || angle < -135) return 2;
    return 3;
}
