// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

template<class Slot>
inline void UpdateMissionAudioSlot(Slot& slot, bool backendLoaded,
    bool backendFailed, bool backendFinished, bool backendStarted,
    bool backendLoading, uint32_t durationMilliseconds) {
    slot.loaded = backendFailed || backendLoaded;
    slot.finished = backendFailed || backendFinished;
    slot.playbackStarted = !backendFailed && backendStarted;
    slot.vcsBackendLoading = !backendFailed && backendLoading;
    slot.durationMilliseconds = backendFailed ? 0 : durationMilliseconds;
}
