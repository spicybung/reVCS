// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

struct CPickupDetails {
    uint16_t revenueRate = 0;
    uint32_t updatedAt = 0;
    std::string textKey;
    std::string missionText;
    bool helpShown = false;

    bool valid() const {
        if (textKey.size() > 8 || missionText.size() > 8)
            return false;
        for (unsigned char value : textKey)
            if (value < 32 || value > 126) return false;
        for (unsigned char value : missionText)
            if (value < 32 || value > 126) return false;
        return true;
    }

    void clear() {
        *this = {};
    }

    template<class Archive> void saveState(Archive& archive) {
        archive(revenueRate, updatedAt, textKey, missionText, helpShown);
    }
};

