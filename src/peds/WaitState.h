// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

inline int32_t VcsWaitAssociation(int32_t state) {
    switch (state) {
    case 12: return 12;
    case 13: return 11;
    case 17: return 156;
    case 18: return 157;
    case 19: return 14;
    case 23: return 163;
    case 24: return 164;
    default: return -1;
    }
}

inline bool VcsWaitBlocksMovement(int32_t state) {
    return state==1||state==12||state==13||state==17||state==18||
        state==19||state==23||state==24;
}

inline bool VcsWaitStateValid(int32_t state) {
    return state>=0 && state<=255;
}
