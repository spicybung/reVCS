// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>

namespace VcsLawCombat {

// Host control adapter. The locomotion speed and rotation rate are supplied
// by the native pedestrian stats and authored locomotion associations.
inline float turn(float current,float target,float nativeRate,float seconds) {
    if(!std::isfinite(current)||!std::isfinite(target)||!std::isfinite(nativeRate)||
        !std::isfinite(seconds)||seconds<=0||nativeRate<=0)return current;
    const float difference=std::remainder(target-current,360.0f);
    const float maximum=std::min(180.0f,nativeRate*50.0f*seconds);
    return std::remainder(current+std::clamp(difference,-maximum,maximum),360.0f);
}

// # Leave room to brake before the arrest, cover or firing position.
inline bool sprintToTarget(bool swat,bool searching,bool arresting,float remaining) {
    if(arresting||!std::isfinite(remaining))return false;
    return remaining>(swat?7.f:searching?10.f:13.f);
}

inline float pursuitOffset(unsigned attempt,bool law,bool swat,unsigned seed,float blocked) {
    if(!attempt)return 0;
    const float side=law&&(seed&1u)?-1.f:1.f;
    const float angle=law&&blocked>.30f?(swat?1.35f:1.18f):.80f;
    return (attempt==1?side:-side)*angle;
}

inline float travel(float distance,float stopDistance,float speed,float seconds) {
    if(!std::isfinite(distance)||!std::isfinite(stopDistance)||!std::isfinite(speed)||
        !std::isfinite(seconds)||speed<=0||seconds<=0)return 0;
    return std::min(std::max(0.0f,distance-std::max(0.0f,stopDistance)),speed*seconds);
}

inline bool canAim(bool visible,bool arresting,float travelled,float seconds,
    float distance,float range,float facingError) {
    return visible&&!arresting&&std::isfinite(distance)&&distance>=0&&distance<=range&&
        std::isfinite(travelled)&&travelled>=0&&std::isfinite(seconds)&&seconds>0&&
        travelled<=.12f*seconds&&std::isfinite(facingError)&&std::fabs(facingError)<=12.0f;
}

} // namespace VcsLawCombat
