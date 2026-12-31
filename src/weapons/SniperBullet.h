// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <cstddef>
#include <cstdint>

enum class eVcsBulletSource : uint8_t {
    None,
    Player,
    AmbientCharacter,
    MissionCharacter
};

struct CVcsSniperBullet {
    bool active = false;
    bool waterImpactHandled = false;
    CVector position{}, velocity{}, origin{};
    size_t weapon = SIZE_MAX;
    int32_t nativeWeapon = -1;
    float damage = 0;
    float expiresAtMilliseconds = 0;
    eVcsBulletSource sourceKind = eVcsBulletSource::None;
    int32_t sourceHandle = -1;
    uint32_t playerShotSerial = 0;
};
