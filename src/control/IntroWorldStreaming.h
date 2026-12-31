// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/Archive.h"
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <vector>

inline CVector IntroSceneAnchor(
    const CTheZones& zones,const CVector& missionPoint,
    bool introProtected) {
    if(!introProtected || (std::isfinite(missionPoint.x)&&std::isfinite(missionPoint.y)&&
       std::hypot(missionPoint.x,missionPoint.y)>1.0f))return missionPoint;
    // The MAIN thread initially leaves Victor at the null position while
    // its first cutscene establishes the truck and base. Streaming must not
    // use (0,0) as the centre of that opening shot. This zone is authored
    // by the retail GAME.DTZ and supplies actual base bounds.
    for(const auto& zone:zones.information)if(zone.name=="ARMYBAS") {
        return {(zone.minimum.x+zone.maximum.x)*0.5f,
                (zone.minimum.y+zone.maximum.y)*0.5f,
                (zone.minimum.z+zone.maximum.z)*0.5f};
    }
    return missionPoint;
}

// Each native camera sector already supplies the complete authored scene.
template<class Browser>
inline std::vector<bool> IntroVisibleSectors(
    const Browser& archive,
    const CVector& camera,
    const CVector& missionFocus,
    bool introProtected, bool cinematic) {
    (void)cinematic;
    auto result=archive.visibleSectorsAt(camera.x,camera.y,true,0);
    if(!introProtected||std::any_of(result.begin(),result.end(),[](bool visible){return visible;}))return result;
    if(!std::isfinite(missionFocus.x)||!std::isfinite(missionFocus.y))return result;
    return archive.visibleSectorsAt(missionFocus.x,missionFocus.y,true,0);
}

inline uint32_t IntroWorldLevel(const CTheZones& zones,
    const CVector& camera,const CVector& missionFocus,
    bool introProtected,uint32_t previous) {
    const CVector& location=introProtected&&
        std::isfinite(missionFocus.x)&&std::isfinite(missionFocus.y)?missionFocus:camera;
    return zones.worldLevelAt(location,previous);
}
