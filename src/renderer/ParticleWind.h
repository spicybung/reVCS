// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ParticleField.h"

class CParticleWindDraw {
public:
    CParticleWindDraw(const CParticle& particle,float seconds,
        const CVector& wind,bool enabled) {
        if(!enabled||!ParticleUsesWindField(particle))return;
        const auto offset=ParticleWindOffset(particle,seconds,wind);
        glPushMatrix();glTranslatef(offset.x,offset.y,offset.z);active=true;
    }
    ~CParticleWindDraw() {if(active)glPopMatrix();}
    CParticleWindDraw(const CParticleWindDraw&)=delete;
    CParticleWindDraw& operator=(const CParticleWindDraw&)=delete;
private:
    bool active=false;
};
