// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

enum class eNativeModelInfoType : std::uint8_t {
    Unknown = 0, Simple = 1, ElementGroup = 5, Vehicle = 6, Pedestrian = 7
};

inline eNativeModelInfoType ReadDtzModelInfoType(
    const std::vector<std::uint8_t>& data, std::uint32_t modelId) {
    using Type = eNativeModelInfoType;
    if (data.size() < 0x40u) return Type::Unknown;
    const auto word = [&](std::size_t at) {
        return std::uint32_t(data[at]) | (std::uint32_t(data[at+1]) << 8) |
            (std::uint32_t(data[at+2]) << 16) | (std::uint32_t(data[at+3]) << 24);
    };
    const auto count = word(0x38);
    const auto table = word(0x3c);
    if (modelId >= count || count > 200000u || table < 0x20u ||
        std::uint64_t(table) + 4ull * count > data.size()) return Type::Unknown;
    const auto record = word(std::size_t(table) + 4u * modelId);
    if (record < 0x20u || std::uint64_t(record) + 0x20u > data.size()) return Type::Unknown;
    switch (data[std::size_t(record)+0x10u]) {
    case 1: return Type::Simple;
    case 5: return Type::ElementGroup;
    case 6: return Type::Vehicle;
    case 7: return Type::Pedestrian;
    default: return Type::Unknown;
    }
}
