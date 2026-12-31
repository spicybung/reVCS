// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdint>

struct CVcsBonusCar {
    uint32_t modelId;
    const char* stem;
    const char* nameKey;
    const char16_t* displayName;
    uint32_t nameHash;
    uint32_t audioModel;
};

inline constexpr std::array<CVcsBonusCar,2> VcsBonusCars{{
    {8100,"shelby","SHELBY",u"Hellenbach GT",0xA9162FF1u,256},
    {8101,"hotrod","HOTROD",u"Thunder-Rodd",0x5A92ADADu,197}
}};

inline constexpr const CVcsBonusCar* VcsBonusCar(uint32_t model) {
    for(const auto& car:VcsBonusCars)
        if(car.modelId==model)return &car;
    return nullptr;
}
