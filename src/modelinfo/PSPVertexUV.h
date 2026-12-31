// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <cstring>

// # A Leeds PSP strip stores GE UVs before the per-strip material scale. Callers validate the aligned vertex record before passing a component.
constexpr unsigned PspUvComponentBytes(unsigned format) {
    return format >= 1u && format <= 3u ? (1u << (format - 1u)) : 0u;
}

inline float PspStripUv(const std::uint8_t* source, unsigned format) {
    if (format == 1u) return float(source[0]) * (1.0f / 128.0f);
    if (format == 2u)
        return float(std::uint16_t(source[0]) | (std::uint16_t(source[1]) << 8)) *
            (1.0f / 32768.0f);
    if (format != 3u) return 0.0f;
    const auto bits = std::uint32_t(source[0]) | (std::uint32_t(source[1]) << 8) |
        (std::uint32_t(source[2]) << 16) | (std::uint32_t(source[3]) << 24);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
