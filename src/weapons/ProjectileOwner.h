// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Projectile.h"
#include <limits>

inline int VcsProjectileOwner(const CScriptWorld& world,
    const CScriptWorld::ScriptProjectile& projectile, size_t pedestrianCount) {
    auto source = projectile.source;
    if (source.kind == CScriptWorld::DamageSourceKind::Vehicle)
        source = VcsProjectileExplosionSource(world, projectile);
    if (source.kind == CScriptWorld::DamageSourceKind::Character) {
        if (source.handle == 0) return -1;
        if (source.handle >= 0 && pedestrianCount < size_t(std::numeric_limits<int>::max()) &&
            size_t(source.handle) < size_t(std::numeric_limits<int>::max()) - pedestrianCount)
            return int(pedestrianCount) + source.handle;
    }
    return std::numeric_limits<int>::max();
}

template <typename VehicleContainer>
inline int VcsProjectileSourceVehicle(const CScriptWorld& world,
    int32_t scriptSlot, const VehicleContainer& vehicles) {
    if (scriptSlot < 0 || size_t(scriptSlot) >= world.scriptProjectiles.size()) return -1;
    const auto& projectile = world.scriptProjectiles[size_t(scriptSlot)];
    if (projectile.source.kind != CScriptWorld::DamageSourceKind::Vehicle ||
        projectile.source.handle < 0) return -1;
    for (size_t index = 0; index < vehicles.size(); ++index)
        if (vehicles[index].scriptHandle == projectile.source.handle) return int(index);
    return -1;
}
