// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PoliceTracking.h"
#include "src/vehicles/VehicleTransition.h"
#include "src/peds/ServiceRoles.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VcsPoliceVehicle {

enum class Mission : uint8_t { Cruise=1, RamFar=2, RamClose=3, BlockFar=4, BlockClose=5, Hold=6 };

struct CrewExit {
    bool active=false;
    float elapsed=0;
    CVector destination{};
    CVehiclePhaseSample phase{};
};

struct Routine {
    CrewExit driverExit;
    CPoliceTargetMemory target;
    Mission mission=Mission::Cruise;
    float cruiseSpeed=0;
    uint16_t stoppedCounter=0;
    float stoppedCounterFraction=0;
    bool targetVisible=false;
    bool leaveRequested=false;
    bool crewGenerated=false;
};

inline Mission chooseMission(bool vcs,int wanted,uint32_t random) {
    bool ram=false;
    {
        if(wanted<=1)ram=(random&2u)!=0;
        else if(wanted==2)ram=(random&7u)>=3;
        else if(wanted==3)ram=(random&7u)>=2;
        else ram=(random&7u)>=1;
    }
    return ram?Mission::RamFar:Mission::BlockFar;
}

inline bool closeMission(Mission mission) {
    return mission==Mission::RamClose||mission==Mission::BlockClose||mission==Mission::Hold;
}

inline bool ramMission(Mission mission) {
    return mission==Mission::RamFar||mission==Mission::RamClose;
}

inline Mission updateMission(Mission mission,float distance,float switchDistance,
    bool avoidRamming,bool ignorePathfinding=false) {
    if(avoidRamming&&ramMission(mission))mission=Mission::BlockFar;
    if((mission==Mission::RamFar||mission==Mission::BlockFar)&&
        (distance<switchDistance||ignorePathfinding))
        return mission==Mission::RamFar?Mission::RamClose:Mission::BlockClose;
    if(closeMission(mission)&&distance>std::max(50.0f,switchDistance)&&!ignorePathfinding)
        return ramMission(mission)?Mission::RamFar:Mission::BlockFar;
    return mission;
}

inline int wantedCruise(bool vcs,int wanted,float handlingVelocity,uint32_t random=0,bool nativePsp=false) {
    if(wanted<=0)return 12+int(random%4u);
    if(wanted==1)return 25;
    if(wanted==2)return 34;
    if(!std::isfinite(handlingVelocity)||handlingVelocity<=0)return 0;
    const float multiplier=wanted==3?(1.1f):wanted==4?1.2f:wanted==5?1.25f:1.3f;
    return int(!nativePsp?handlingVelocity*(multiplier*60.0f):
        (60.0f*handlingVelocity)*multiplier);
}

inline int mellowCruise(int cruise,int wanted,bool targetInVehicle,float distance,float nativeSpeed) {
    if(wanted==1) {
        if(targetInVehicle)cruise=distance<10?15:distance<20?22:25;
        else cruise=distance<20?5:distance<40?13:25;
    } else if(wanted==2) {
        if(targetInVehicle)cruise=distance<10?27:distance<20?30:34;
        else cruise=distance<20?5:distance<40?18:34;
    }
    if(!targetInVehicle&&nativeSpeed<.07f&&distance<30)cruise=std::min(cruise,10);
    return cruise;
}

inline uint16_t stoppedCounter(uint16_t previous,float nativeTimeStep,bool nativePsp=false) {
    if(!std::isfinite(nativeTimeStep)||nativeTimeStep<=0)return previous;
    const float scale=nativePsp?16.6666660308837890625f:16.666667938232421875f;
    return uint16_t(uint32_t(float(previous)+nativeTimeStep*scale)&0xffffu);
}

inline void advanceStoppedCounter(Routine& routine,float nativeTimeStep,bool nativePsp=false,bool vcs=true) {
    if(!std::isfinite(nativeTimeStep)||nativeTimeStep<=0)return;
    if(nativePsp) {
        // # VCS PSP stores the truncated halfword after every update in both close-pursuit missions.
        routine.stoppedCounter=stoppedCounter(routine.stoppedCounter,nativeTimeStep,true);
        routine.stoppedCounterFraction=0;
        return;
    }
    const double scale=nativePsp?16.6666660308837890625:16.666667938232421875;
    const double fraction=std::isfinite(routine.stoppedCounterFraction)?
        std::clamp(double(routine.stoppedCounterFraction),0.0,0.999999):0.0;
    const double total=fraction+double(nativeTimeStep)*scale;
    const double whole=std::floor(total);
    routine.stoppedCounterFraction=float(total-whole);
    routine.stoppedCounter=uint16_t((uint32_t(routine.stoppedCounter)+
        uint32_t(std::fmod(whole,65536.0)))&0xffffu);
}

inline float stopSpeed(Mission mission) {
    return ramMission(mission)?.05f:.04f;
}

inline bool leaveCar(bool vcs,Mission mission,float planarDistance,bool targetInVehicle,
    bool targetUpsideDown,float targetNativeSpeed,uint16_t counter,bool tank,uint32_t vehicleSeed) {
    if(!closeMission(mission)||planarDistance>=(14.0f))return false;
    if(tank)return false;
    return !targetInVehicle||targetUpsideDown||
        (targetNativeSpeed<stopSpeed(mission)&&counter>(100u));
}

inline unsigned passengers(bool vcs,uint32_t nativeModel,eServiceRole role,
    int wanted,bool twoWheels,bool water) {
    if(twoWheels||water)return 0;
    {
        switch(nativeModel) {
        case 193:case 234:return 3;
        case 207:case 218:case 246:return wanted>1?1:0;
        case 204:return role==eServiceRole::Vice?1:0;
        default:return 0;
        }
    }
    switch(role) {
    case eServiceRole::Fbi:case eServiceRole::Swat:return 3;
    case eServiceRole::Police:case eServiceRole::Army:return wanted>1?1:0;
    case eServiceRole::Vice:return 1;
    default:return 0;
    }
}

}
