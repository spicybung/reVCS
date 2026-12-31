// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cmath>

struct CVehicleEntryInput {
    float remaining=0;
    float recoveryAllowance=0;
    float heldX=0,heldY=0;

    void advance(float seconds,bool recovering=false) {
        if(remaining<=0||seconds<=0||!std::isfinite(seconds))return;
        // # Allow a short landing or roll to finish before searching for a door.
        if(recovering&&recoveryAllowance>0) {
            const float delay=seconds<recoveryAllowance?seconds:recoveryAllowance;
            recoveryAllowance-=delay;
            seconds-=delay;
        }
        remaining=seconds<remaining?remaining-seconds:0;
    }

    void press(float x,float y) {
        remaining=.4f;
        recoveryAllowance=.55f;
        heldX=x;
        heldY=y;
    }

    bool continuingDirection(float x,float y) {
        const float length=std::hypot(x,y);
        const float previous=std::hypot(heldX,heldY);
        if(previous>=.5f&&length>=.5f) {
            const float alignment=x*heldX+y*heldY;
            if(alignment>=.9f*previous*length)return true;
            if(alignment<-.5f*previous*length)remaining=0;
        }
        heldX=heldY=0;
        return false;
    }
};
