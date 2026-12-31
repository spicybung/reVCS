// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

inline bool VcsWaterDepthAllowsContact(float worldZ,float& waterHeight) {
    if(waterHeight-worldZ>50.0f) {
        waterHeight=0;
        return false;
    }
    return true;
}
