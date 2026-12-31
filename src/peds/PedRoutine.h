// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/NativeRandom.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

enum class ePedRoutinePhase : uint8_t {
    None, TrafficLight, CrossRoad, CrossRoadLook, DoubleBack, FinishFlee, Chat, NoRoute
};

struct CPedRoutineState {
    ePedRoutinePhase phase=ePedRoutinePhase::None;
    float remaining=0,animationTime=0,chatCooldown=0,chatCheck=0,speechDelay=0;
    uint64_t attractor=0;
    size_t attractorSlot=SIZE_MAX;
    float attractorRetry=0,attractorTime=0;
    float attractorSitDown=0,attractorStandUp=0;
    static constexpr float benchIdleSeconds=2.0f;
    static constexpr int32_t seatDownAnimation(bool vcs) {return 162;}
    static constexpr int32_t seatUpAnimation(bool vcs) {return 163;}
    static constexpr int32_t seatIdleAnimation(bool vcs) {return 164;}
    bool attractorWaiting=false;
    void releaseAttractor() {
        if(!attractor)return;
        attractor=0;attractorSlot=SIZE_MAX;attractorWaiting=false;attractorTime=0;
        attractorSitDown=attractorStandUp=0;
        attractorRetry=12.f;rejoinRoute=true;
    }
    int32_t chatPartner=-1;
    uint64_t chatPartnerIdentity=0;
    uint32_t routeNode=UINT32_MAX,routeNext=UINT32_MAX,random=0;
    bool crossingReady=false,rejoinRoute=false,fleeRecoveryWalking=false;
    bool chatTalking=false,chatScratching=false;

    bool active() const {return phase!=ePedRoutinePhase::None;}
    bool chatting() const {return phase==ePedRoutinePhase::Chat;}
    bool crossing() const {
        return phase==ePedRoutinePhase::TrafficLight||
            phase==ePedRoutinePhase::CrossRoad||phase==ePedRoutinePhase::CrossRoadLook;
    }
    void clear() {
        if(chatting())chatCooldown=30.0f;
        phase=ePedRoutinePhase::None;remaining=0;animationTime=0;
        chatPartner=-1;chatPartnerIdentity=0;speechDelay=0;
        fleeRecoveryWalking=false;
        chatTalking=false;chatScratching=false;
    }
    void begin(ePedRoutinePhase next,float seconds) {
        clear();phase=next;remaining=std::max(0.0f,seconds);
    }
    void advance(float seconds) {
        if(!std::isfinite(seconds)||seconds<=0)return;
        const float dt=std::min(seconds,.1f);
        remaining=std::max(0.0f,remaining-dt);
        chatCooldown=std::max(0.0f,chatCooldown-dt);
        chatCheck=std::max(0.0f,chatCheck-dt);
        speechDelay=chatting()?speechDelay-dt:std::max(0.0f,speechDelay-dt);
        if(active()) {
            const float previous=animationTime;
            animationTime+=dt;
            if(phase==ePedRoutinePhase::DoubleBack&&previous<1.0f&&animationTime>=1.0f)
                remaining=std::max(0.0f,remaining-.5f);
        }
    }
    uint32_t nextRandom() {
        if(!random)random=1;
        return VcsNativeRandom(random);
    }
    float roadLookSeconds() {
        if(!random)random=1;
        return 2.0f+float(NativeRandomRange(random,3000))*.001f;
    }
};

// # PSP 0x12B140, table 0x379280.
inline int32_t PedRoutineAnimation(const CPedRoutineState& routine,bool vcs) {
    switch(routine.phase) {
    case ePedRoutinePhase::CrossRoad:return 11;
    case ePedRoutinePhase::DoubleBack:return routine.animationTime>=1.0f?148:(11);
    case ePedRoutinePhase::CrossRoadLook:return 149;
    case ePedRoutinePhase::FinishFlee:return routine.fleeRecoveryWalking?149:(12);
    case ePedRoutinePhase::Chat:return routine.chatScratching?148:
        routine.chatTalking?(14):-1;
    default:return -1;
    }
}

inline float PedRoutineAnimationTime(const CPedRoutineState& routine) {
    return routine.phase==ePedRoutinePhase::DoubleBack&&routine.animationTime>=1.0f?
        routine.animationTime-1.0f:routine.animationTime;
}

inline bool PedRoutineChatTypes(int32_t first,int32_t second) {
    if(first<4||second<4||first>22||second>22)return false;
    if(first==second)return true;
    if(first==18||second==6)return false;
    return !(first>=7&&first<=15)&&!(second>=7&&second<=15);
}

inline bool AdvancePedCrossingWait(CPedRoutineState& routine,bool green,
    bool vehicleApproaching) {
    using Phase=ePedRoutinePhase;
    if(routine.phase==Phase::TrafficLight) {
        if(routine.remaining>0||!green||vehicleApproaching)return true;
        routine.clear();routine.crossingReady=true;return false;
    }
    if(routine.phase==Phase::CrossRoad&&routine.remaining<=0) {
        if((routine.nextRandom()&1u)==0) {
            const float duration=routine.roadLookSeconds();
            routine.begin(Phase::CrossRoadLook,duration);
        } else {routine.clear();routine.crossingReady=true;}
    } else if(routine.phase==Phase::CrossRoadLook&&routine.remaining<=0) {
        routine.clear();routine.crossingReady=true;
    }
    return routine.crossing()||vehicleApproaching;
}
