// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

inline uint32_t VcsNativeRandom(uint32_t& state) {
    const int32_t seed = static_cast<int32_t>(state);
    int64_t next = int64_t(16807) * (seed % 127773) - int64_t(2836) * (seed / 127773);
    if (next <= 0) next += 2147483647;
    state = static_cast<uint32_t>(next);
    return state;
}

inline float NativeRandomUnit(uint32_t& state) {
    return float(VcsNativeRandom(state)) / 2147483647.0f;
}

inline uint32_t NativeRandomRangeFromValue(uint32_t value, uint32_t limit) {
    return uint32_t((uint64_t(value) * limit) >> 31);
}

inline uint32_t NativeRandomRange(uint32_t& state, uint32_t limit) {
    return NativeRandomRangeFromValue(VcsNativeRandom(state), limit);
}
