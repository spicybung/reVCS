// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

struct CNativeModelTime {
    bool timed = false;
    uint8_t on = 0;
    uint8_t off = 0;
    int32_t otherModel = -1;
};

inline uint32_t NativeTimeWord(const std::vector<uint8_t>& data, size_t offset) {
    return uint32_t(data[offset]) | (uint32_t(data[offset + 1u]) << 8u) |
        (uint32_t(data[offset + 2u]) << 16u) | (uint32_t(data[offset + 3u]) << 24u);
}

inline CNativeModelTime ReadNativeModelTime(
    const std::vector<uint8_t>& data, size_t modelOffset, bool vcs) {
    CNativeModelTime time;
    const size_t clockOffset = 0x40u;
    if (modelOffset > data.size() || data.size() - modelOffset <= 0x10u ||
        data[modelOffset + 0x10u] != 3u || data.size() - modelOffset < clockOffset + 8u)
        return time;
    const size_t clock = modelOffset + clockOffset;
    const uint8_t on = data[clock];
    const uint8_t off = data[clock + 4u];
    time.timed = true;
    time.on = on;
    time.off = off;
    if (data.size() - clock >= 12u) {
        const uint32_t other = NativeTimeWord(data, clock + 8u);
        if (other <= INT32_MAX) time.otherModel = int32_t(other);
    }
    return time;
}

inline bool NativeModelTimeVisible(const CNativeModelTime& time, float hour) {
    if (!time.timed || !std::isfinite(hour)) return true;
    float current = hour;
    if (current < 0.0f || current >= 24.0f) {
        current = std::fmod(current, 24.0f);
        if (current < 0.0f) current += 24.0f;
    }
    const int currentHour = int(current);
    if (time.on > time.off) return currentHour >= time.on || currentHour < time.off;
    return currentHour >= time.on && currentHour < time.off;
}

inline bool NativeModelCanRender(const CNativeModelTime& time, float hour,
    bool modelResident, bool otherResident) {
    return modelResident && (NativeModelTimeVisible(time, hour) ||
        (time.otherModel >= 0 && !otherResident));
}

inline CNativeModelTime NativeObjectTime(const std::vector<uint8_t>& data,
    int32_t model, bool vcs) {
    if (model < 0 || data.size() < 0x40u) return {};
    const uint32_t count = NativeTimeWord(data, 0x38u);
    const uint32_t table = NativeTimeWord(data, 0x3cu);
    const uint64_t slot = uint64_t(table) + uint64_t(uint32_t(model)) * 4u;
    if (table < 0x20u || uint32_t(model) >= count || slot + 4u > data.size()) return {};
    const uint32_t offset = NativeTimeWord(data, size_t(slot));
    if (offset < 0x20u) return {};
    auto time = ReadNativeModelTime(data, offset, vcs);
    if (time.otherModel >= 0 && uint32_t(time.otherModel) >= count) time.otherModel = -1;
    return time;
}

template<class Resident>
inline bool NativeObjectTimeAllowsDraw(const std::vector<uint8_t>& data,
    int32_t model, bool vcs, float hour, const Resident& resident) {
    const auto time = NativeObjectTime(data, model, vcs);
    if (NativeModelTimeVisible(time, hour)) return true;
    return time.otherModel >= 0 && resident(model) && !resident(time.otherModel);
}
