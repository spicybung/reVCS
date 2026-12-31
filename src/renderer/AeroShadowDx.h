// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroCascades.h"

namespace VcsDx {
#ifdef REVCS_ENABLE_DIRECTX
void resetAeroShadows();
bool prepareAeroShadows(const CAeroCascades& cascades,const CAeroNightLight& moon,unsigned size);
bool beginAeroCascade(unsigned cascade);
bool beginAeroActor(const CAeroMoonShadowFrame& frame,unsigned size,
    const std::array<float,3>* localLight=nullptr);
void endAeroShadow();
void clearAeroActor();
#else
inline void resetAeroShadows(){}
inline bool prepareAeroShadows(const CAeroCascades&,const CAeroNightLight&,unsigned){return false;}
inline bool beginAeroCascade(unsigned){return false;}
inline bool beginAeroActor(const CAeroMoonShadowFrame&,unsigned,const std::array<float,3>* =nullptr){return false;}
inline void endAeroShadow(){}
inline void clearAeroActor(){}
#endif
}
