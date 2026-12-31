// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>

inline uint8_t PspExpandFiveBits(unsigned value) {
    value &= 31u;
    return uint8_t((value << 3u) | (value >> 2u));
}

inline uint8_t PspExpandSixBits(unsigned value) {
    value &= 63u;
    return uint8_t((value << 2u) | (value >> 4u));
}

inline std::array<uint8_t, 4> PspDecodeColor(uint32_t value, unsigned format) {
    switch (format) {
    case 0u:
        return {PspExpandFiveBits(value), PspExpandSixBits(value >> 5u),
            PspExpandFiveBits(value >> 11u), 255u};
    case 1u:
        return {PspExpandFiveBits(value), PspExpandFiveBits(value >> 5u),
            PspExpandFiveBits(value >> 10u), uint8_t(value & 0x8000u ? 255u : 0u)};
    case 2u:
        return {uint8_t((value & 15u) * 17u), uint8_t(((value >> 4u) & 15u) * 17u),
            uint8_t(((value >> 8u) & 15u) * 17u), uint8_t(((value >> 12u) & 15u) * 17u)};
    case 3u:
        return {uint8_t(value), uint8_t(value >> 8u), uint8_t(value >> 16u), uint8_t(value >> 24u)};
    default:
        return {};
    }
}
