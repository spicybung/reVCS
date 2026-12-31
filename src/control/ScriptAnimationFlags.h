// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

// # The two JER_A1 handoff clips share a script tick and use full-body tracks.
inline bool VcsPagerHandoff(int32_t group,int32_t animation) {
    return group==96 && (animation==428 || animation==429);
}

inline bool VcsPspScriptForcesPartial(uint16_t opcode, int32_t group, bool psp) {
    if (!psp) return false;
    if (opcode == 0x0414u) return true;
    if (opcode == 0x04B4u) return group != 90 && group != 120 && group != 121;
    return false;
}
