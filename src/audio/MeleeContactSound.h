// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "src/core/Game.h"

inline const CNativeSoundSample* MeleeContactSample(
    const CNativeAudioCatalog& catalog, const CSoundEvent& event,
    bool vcs, bool psp, int nativeWeaponId, uint32_t variation) {
    if (event.type != eSound::Melee || event.nativeSpeech >= 0) return nullptr;
    const int cue = event.nativePedAudioEvent;
    if (cue >= 0 && !(cue >= 0x25 && cue <= 0x30) && cue != 0x32 && cue != 0x33 &&
        !((cue == 0x36 || (cue >= 0xE0 && cue <= 0xE7) || cue == 0xEA || cue == 0xEC)))
        return nullptr;

    if (cue == 0x36) return catalog.vcsSample(16, 1, psp);

    unsigned slot;
    if (event.meleeHitSolid) {
        // # Hitting an object. PSP 0xD2AB4.
        slot = psp ? 119u + variation % 6u : 99u + (variation & 3u);
    } else if ((cue >= 0xE0) && cue <= 0xE7) {
        // # Original CCombatManager fight-row events. Each event selects a fixed recording.
        static constexpr unsigned ps2Slots[] = {8, 9, 133, 190, 191, 231, 232, 269};
        return catalog.vcsSharedSample(0, ps2Slots[cue - 0xE0], psp);
    } else if ((cue == 0xEA || cue == 0xEC)) {
        return catalog.vcsSharedSample(0, cue == 0xEA ? 193u : 192u, psp);
    } else if ((cue >= 0x25 && cue <= 0x30) || (cue < 0 && nativeWeaponId <= 1)) {
        const unsigned move = cue >= 0 ? unsigned(cue - 0x25) / 3u : variation % 4u;
        slot = ((psp ? 186u : 148u)) + move;
    } else if (nativeWeaponId == 2 || nativeWeaponId == 5 || nativeWeaponId == 8 ||
        nativeWeaponId == 9 || nativeWeaponId == 10) {
        const unsigned stab = cue < 0 ? variation & 1u : unsigned(cue == 0x32);
        slot = ((psp ? 232u : 192u)) + stab;
    } else if (nativeWeaponId == 7) {
        slot = ((psp ? 214u : 176u)) + (variation & 1u);
    } else {
        slot = (psp ? 14u : 10u);
    }
    return catalog.vcsSample(0, slot, psp);
}
