// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

// # VCS 0x432BE8, 0x42AC84
struct CVcsViceDispatchState {
    uint32_t lastCreatedAt = 0;
    uint32_t crewSequence = 0;
};

inline bool VcsViceDispatchEligible(const CVcsViceDispatchState& state,
    int wanted, uint32_t now, bool carLoaded, bool viceOneLoaded, bool viceTwoLoaded) {
    return wanted >= 3 && state.crewSequence < 4 &&
        state.lastCreatedAt + uint32_t(120000) < now &&
        carLoaded && viceOneLoaded && viceTwoLoaded;
}

inline uint32_t VcsViceCrewModel(uint32_t sequence) {
    return sequence < 2 ? 117u : 118u;
}

inline void CommitVcsViceDispatch(CVcsViceDispatchState& state, uint32_t now) {
    state.crewSequence = (state.crewSequence + 1u) % 4u;
    state.lastCreatedAt = now;
}

inline bool VcsViceExitGate(bool lawFlag,float planarDistance,bool playerInVehicle,
    bool targetBypassesStoppedCheck,float playerNativeSpeed,uint16_t stoppedCounter) {
    return lawFlag&&planarDistance<14.0f&&
        (!playerInVehicle||targetBypassesStoppedCheck||(playerNativeSpeed<.05f&&stoppedCounter>=101));
}
