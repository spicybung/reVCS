// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AeroNightLight.h"

namespace VcsDx11 {
#ifdef REVCS_ENABLE_DIRECTX
void resetMoon();
bool beginMoon(const CAeroNightLight& light,const CAeroMoonShadowFrame& frame,unsigned size);
void endMoon();
#else
inline void resetMoon(){}
inline bool beginMoon(const CAeroNightLight&,const CAeroMoonShadowFrame&,unsigned){return false;}
inline void endMoon(){}
#endif
}
