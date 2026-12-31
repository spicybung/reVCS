// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/VehicleModelInfo.h"
#include "src/control/ArmyTolerance.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VcsStreetMods {

inline bool automobile(const CVehicleDefinition& model) {
    return model.domain==eVehicleDomain::Road&&model.nativeType==0;
}

struct Nitro {
    uint8_t charges=0;
    float phase=1;
    bool pressed=false;

    bool active() const { return phase<0; }
    bool ready() const { return charges>0&&phase>=1; }

    void interrupt() {
        if(active())phase=0;
        pressed=false;
    }

    // # SA 0x6A3EA0 uses negative phase for a burn and positive phase for refilling.
    bool update(float seconds,bool button,bool canDrive,float gas) {
        if(!canDrive) {
            interrupt();
            pressed=button;
            return false;
        }
        if(!(seconds>0)||!std::isfinite(seconds))return false;
        const bool trigger=button&&!pressed;
        pressed=button;
        const float step=.001f*std::min(3.f,seconds*50.f);
        if(ready()&&trigger&&gas>.05f) {
            --charges;
            phase=-.000001f;
        }
        if(active()) {
            phase-=step;
            if(phase<=-1)phase=0;
            return gas>0;
        }
        if(charges)phase=std::min(1.f,phase+step*std::clamp(1.f-gas,.25f,1.f));
        return false;
    }
};

struct Equipment {
    bool hydraulics=false;
    bool neon=false;
    bool turboCharger=false;
    uint8_t palette=0;
    Nitro nitro;

    bool installed() const { return hydraulics||neon||turboCharger||nitro.charges||nitro.active(); }
    void installTurbo() {
        if(hydraulics||turboCharger)return;
        turboCharger=true;
        nitro={5,1.f,false};
    }
    template<class Archive> void saveState(Archive& ar) {
        ar(hydraulics,neon,turboCharger,palette,nitro.charges,nitro.phase);
    }
    bool valid() const {
        return palette<9&&nitro.charges<=(turboCharger?5:2)&&std::isfinite(nitro.phase)&&
            nitro.phase>=-1&&nitro.phase<=1&&(!hydraulics||(!turboCharger&&!nitro.charges&&nitro.phase==1));
    }
};

inline Equipment gangEquipment(const CVehicleDefinition& model,int gang,bool enabled,
    bool civilian,uint32_t seed) {
    Equipment kit;
    if(!enabled||!civilian||!automobile(model)||gang<0||gang>=9||
        (gang==CFortBaxterRetailResponse::GangId))return kit;
    // # Mix a copy of the spawn seed without advancing traffic, paint or pedestrian selection.
    seed^=seed>>16;
    seed*=0x7feb352du;
    seed^=seed>>15;
    seed*=0x846ca68bu;
    seed^=seed>>16;
    kit.palette=uint8_t(gang);
    kit.neon=seed%3u==0;
    if((seed/3u)%20u==0)kit.nitro.charges=2;
    else kit.hydraulics=true;
    return kit;
}

template<class Runtime>
inline bool hydraulicDriver(const Runtime& runtime) {
    if(!runtime.extendedAndSaFeatures||runtime.occupiedVehicle<0||runtime.playerVehicleSeat>=0||
        size_t(runtime.occupiedVehicle)>=runtime.vehicles.size())return false;
    const auto& car=runtime.vehicles[size_t(runtime.occupiedVehicle)];
    return car.streetMods.hydraulics&&!car.wrecked&&!car.charred;
}

template<class Input,class Pad>
inline void controller(Input& input,const Pad& pad,bool hydraulics) {
    if(!hydraulics) {
        input.nitro=input.nitro||pad.down(19);
        return;
    }
    input.hydraulicsToggle=input.hydraulicsToggle||pad.down(18);
    if(!pad.down(19))return;
    input.hydraulicsX=std::clamp(float(pad.pad[2])/128.f,-1.f,1.f);
    input.hydraulicsY=std::clamp(float(pad.pad[3])/128.f,-1.f,1.f);
    input.hydraulicsAll=input.hydraulicsX==0&&input.hydraulicsY==0;
}

}
