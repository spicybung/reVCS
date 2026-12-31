// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

struct CVcsCharacterScriptFlags {
    uint8_t evasiveDirection = 0;
    bool acceptsPairedActions = true;
    bool ignoreMeleeImpacts = false;
    bool disablePlayerLeaderAnimationGroup = false;
};
