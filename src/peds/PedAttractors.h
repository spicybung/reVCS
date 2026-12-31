// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AmbientRoutines.h"

inline const CNativePedAttractor* AdvancePedAttractor(CGame& runtime,
    const CPathFind& paths,const CWorld* world,
    std::vector<CTrafficActor>& actors,size_t index,float dt,bool allowed) {
    auto& ped=runtime.pedestrians[index];
    auto& actor=actors[index];
    auto& routine=ped.routine;
    const auto* link=AmbientPedestrianLink(paths,actor);
    // # Never divert script actors, organized groups, traffic or a crossing.
    if(!allowed||!world||world->pedAttractors.empty()||!AmbientRoutineAvailable(ped)||
       !ped.stats.valid||ped.serviceRole!=eServiceRole::Civilian||
       actor.vehicle||actor.water||actor.crossingCommitted||(link&&link->crossesRoad)||
       ped.fortBaxterSoldier||ped.turfWarActorId||ped.patrol.group||
       ped.psychicControlled||ped.contact.active()||ped.bulletReaction.active(runtime.elapsed)||ped.ragdoll.active||
       (ped.ragdoll.requested&&!ped.ragdoll.failed)||ped.infectedEncounter.active()||
       (routine.active()&&routine.phase!=ePedRoutinePhase::NoRoute)) {
        routine.releaseAttractor();
        return nullptr;
    }
    const auto& origin=actor.position;
    const auto planar=[&](const auto& slot) {
        return std::hypot(slot.position.x-origin.x,slot.position.y-origin.y);
    };
    const auto reachable=[&](const auto& slot) {
        if(!slot.identity||slot.area!=runtime.visibleArea||std::fabs(slot.position.z-origin.z)>1.25f)
            return false;
        uint8_t surface=0;
        CVector normal{};
        const CVector top{slot.position.x,slot.position.y,slot.position.z+.75f};
        const CVector bottom{slot.position.x,slot.position.y,slot.position.z-1.f};
        const float hit=TraceNativeGround(*world,top,bottom,surface,&normal);
        if(!(hit>=0.f&&hit<1.f&&normal.z>.55f))return false;
        const CVector ground{top.x,top.y,top.z+(bottom.z-top.z)*hit};
        return std::fabs(ground.z-origin.z)<=.55f&&
          NativeBodyClear(*world,ground,NativeCharacterBody())&&
          TraceNativeSegment(*world,{origin.x,origin.y,origin.z+.85f},
             {ground.x,ground.y,ground.z+.85f})>=.99f;
    };
    const auto atSpot=[&](const CNativePedAttractor& slot) {
        return planar(slot)<=(slot.benchSeat?.25f:.55f)&&
            (!slot.benchSeat||std::fabs(std::remainder(slot.heading-actor.yaw,360.f))<=16.f);
    };
    const auto startVisit=[&](const CNativePedAttractor& slot) {
        routine.attractorWaiting=true;
        routine.attractorTime=3.f;
        routine.attractorSitDown=routine.attractorStandUp=0;
        if(!slot.benchSeat||!runtime.missionEnvironment||!runtime.missionEnvironment->animationDuration)return;
        const auto& duration=runtime.missionEnvironment->animationDuration;
        const auto down=duration(0,CPedRoutineState::seatDownAnimation(paths.vcs));
        const auto up=duration(0,CPedRoutineState::seatUpAnimation(paths.vcs));
        const auto idle=duration(0,CPedRoutineState::seatIdleAnimation(paths.vcs));
        if(!(down>.01f&&down<=6.f&&up>.01f&&up<=6.f&&idle>.01f&&std::isfinite(idle)))return;
        routine.attractorSitDown=down;
        routine.attractorStandUp=up;
        routine.attractorTime=down+CPedRoutineState::benchIdleSeconds+up;
    };
    if(routine.attractor) {
        if(routine.attractorSlot>=world->pedAttractors.size()) {
            routine.releaseAttractor();return nullptr;
        }
        const auto& slot=world->pedAttractors[routine.attractorSlot];
        if(slot.identity!=routine.attractor||slot.area!=runtime.visibleArea||
           !(std::fabs(slot.position.z-origin.z)<=1.25f)||!(planar(slot)<9.f)||
           actor.blockedSeconds>.75f||!(routine.attractorTime>0.f)) {
            routine.releaseAttractor();return nullptr;
        }
        routine.attractorTime=std::max(0.f,routine.attractorTime-dt);
        if(!routine.attractorWaiting&&atSpot(slot))startVisit(slot);
        ped.state=routine.attractorWaiting?ePedState::Idle:ePedState::Walk;
        ped.combatSpeed=0;
        return &slot;
    }
    routine.attractorRetry=std::max(0.f,routine.attractorRetry-dt);
    if(routine.attractorRetry>0.f)return nullptr;
    // # Use the ped's existing seeded routine stream, not the mission RNG.
    routine.attractorRetry=2.f+float(routine.nextRandom()%150u)*.01f;
    size_t best=SIZE_MAX;
    float nearest=6.f;
    for(size_t i=0;i<world->pedAttractors.size();++i) {
        const auto& slot=world->pedAttractors[i];
        // A standing visit is supported for authored pedestrian-behaviour
        // slots observed in VCS and plausible probabilistic attractors.
        // Subtype-specific sitting/purchase/scenario tasks are not guessed.
        if((slot.type==3&&slot.subtype>4)||!slot.probability||slot.probability>100)continue;
        const float d=planar(slot);
        if(!(d<nearest)||!reachable(slot))continue;
        bool occupied=false;
        for(size_t p=0;p<actors.size()&&p<runtime.pedestrians.size();++p) {
            const auto& other=runtime.pedestrians[p];
            if(p!=index&&other.health>0&&other.renderAlpha&&other.routine.attractor==slot.identity) {
                occupied=true;break;
            }
        }
        if(occupied||routine.nextRandom()%100u>=slot.probability)continue;
        nearest=d;best=i;
    }
    if(best==SIZE_MAX)return nullptr;
    if(routine.phase==ePedRoutinePhase::NoRoute)routine.clear();
    const auto& slot=world->pedAttractors[best];
    routine.attractor=slot.identity;
    routine.attractorSlot=best;
    routine.attractorWaiting=false;
    routine.attractorTime=7.f;
    if(atSpot(slot))startVisit(slot);
    ped.state=routine.attractorWaiting?ePedState::Idle:ePedState::Walk;
    ped.combatSpeed=0;
    return &slot;
}
