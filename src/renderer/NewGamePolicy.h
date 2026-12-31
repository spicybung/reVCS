// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <functional>

inline bool HasAnyGameSave(const std::function<bool(int)>& slotExists) {
    if (!slotExists) return false;
    for (int slot = 1; slot <= 8; ++slot) {
        if (slotExists(slot)) return true;
    }
    return false;
}

inline bool ShouldConfirmNewGame(bool storylineStarted, bool savesFound) {
    return storylineStarted || savesFound;
}
