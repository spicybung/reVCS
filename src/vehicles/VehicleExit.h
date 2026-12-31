// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

inline bool VehicleExitMayCrossSeats(bool vcs,bool saddle,bool privileged,
    bool oppositeOccupied,bool oppositeReserved) {
    if(saddle)return true;
    if(oppositeOccupied)return privileged;
    return true;
}

inline unsigned VehicleExitOppositeSeat(unsigned nativeSeat,bool rightHandSide) {
    return (nativeSeat>=2?2u:0u)+(rightHandSide?0u:1u);
}

inline bool VehicleExitMayReposition(bool player,uint8_t creationSource) {
    return player||creationSource==2;
}
