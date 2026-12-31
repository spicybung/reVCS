// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/BulletImpact.h"

using VcsBulletReaction = CBulletReaction;

template <typename Duration>
bool StartVcsBulletReaction(VcsBulletReaction& reaction,
    uint8_t direction, float now, Duration resolveDuration) {
    return StartNativeBulletReaction(reaction, true, direction, now, resolveDuration);
}
