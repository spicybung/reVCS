// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

struct CWaterCannonSample {
    std::array<float,3> position{};
    std::array<float,3> nativeVelocity{};
    bool active=false;

    template<class Archive> void saveState(Archive& archive) {
        archive(position,nativeVelocity,active);
    }
};

struct CWaterCannon {
    int32_t ownerSlot=-1,ownerScriptHandle=-1;
    uint8_t current=0;
    uint32_t startedAt=0;
    std::array<CWaterCannonSample,16> samples{};

    template<class Archive> void saveState(Archive& archive) {
        archive(ownerSlot,ownerScriptHandle,current,startedAt,samples);
    }
};
