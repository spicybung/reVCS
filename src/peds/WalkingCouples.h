// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "AmbientRoutines.h"

namespace VcsWalkingCouples {

constexpr float spacing=1.05f;
constexpr float radians=.01745329251994329577f;

inline bool civilType(int type) {return type==4||type==5;}

inline bool compatible(int first,int second,float speedA,float speedB) {
    return civilType(first)&&civilType(second)&&first!=second&&
        std::isfinite(speedA)&&std::isfinite(speedB)&&speedA>=.75f&&speedB>=.75f&&
        std::fabs(speedA-speedB)<=.45f;
}

inline bool attempt(bool extended,int type,uint32_t& seed) {
    return extended&&civilType(type)&&NativeRandomUnit(seed)>.9f;
}

inline float gait(const CGame& runtime,const CPedStats& stats) {
    if(runtime.missionEnvironment&&runtime.missionEnvironment->animationMovementSpeed) {
        const float speed=runtime.missionEnvironment->animationMovementSpeed(stats.animationGroup,0);
        if(std::isfinite(speed)&&speed>0)return speed;
    }
    return runtime.pedestrianWalkSpeed;
}

inline CVector beside(const CTrafficActor& leader,bool right) {
    const float angle=leader.yaw*radians,side=right?spacing:-spacing;
    return {leader.position.x+std::sin(angle)*side,leader.position.y-std::cos(angle)*side,
        leader.position.z};
}

inline void link(CPed& lead,size_t first,CPed& follow,size_t second,
    bool right,uint32_t seed) {
    if(!lead.speechIdentity)lead.speechIdentity=NewCharacterSpeechIdentity();
    if(!follow.speechIdentity)follow.speechIdentity=NewCharacterSpeechIdentity();
    lead.partner={};follow.partner={};
    lead.partner.index=int32_t(second);follow.partner.index=int32_t(first);
    lead.partner.identity=follow.speechIdentity;follow.partner.identity=lead.speechIdentity;
    lead.partner.rightHand=right;follow.partner.rightHand=!right;
    lead.partner.leader=true;
    lead.partner.random=seed%2147483646u+1;
    follow.partner.random=(seed^0x58931A97u)%2147483646u+1;
}

inline void release(CPed& ped) {
    if(!ped.partner.leader)ped.routine.rejoinRoute=true;
    ped.partner={};
}

inline int32_t match(const CGame& runtime,size_t index,size_t count) {
    const auto& ped=runtime.pedestrians[index];
    const auto mutual=[&](size_t slot) {
        if(slot==index||slot>=count)return false;
        const auto& other=runtime.pedestrians[slot];
        return other.speechIdentity==ped.partner.identity&&other.partner.identity==ped.speechIdentity&&
            other.partner.leader!=ped.partner.leader&&other.partner.rightHand!=ped.partner.rightHand;
    };
    if(ped.partner.index>=0&&mutual(size_t(ped.partner.index)))return ped.partner.index;
    for(size_t slot=0;slot<count;++slot)if(mutual(slot))return int32_t(slot);
    return -1;
}

inline bool available(const CPed& ped,float now) {
    return AmbientRoutineAvailable(ped)&&ped.stats.valid&&civilType(ped.stats.pedType)&&
        ped.serviceRole==eServiceRole::Civilian&&!ped.patrol.group&&!ped.turfWarActorId&&
        !ped.routine.active()&&!ped.routine.attractor&&!ped.ragdoll.active&&!ped.psychicControlled&&
        !ped.infectedEncounter.active()&&!ped.bulletReaction.active(now)&&!ped.extendedCrouch&&
        (ped.state==ePedState::Walk||ped.state==ePedState::Idle);
}

inline void shareThreat(CPed& witness,const CPed& victim,
    const CVector& origin,float now) {
    if(!available(witness,now)||victim.scriptHandle>=0||victim.populationFadeOut||
        victim.serviceVehicleIdentity||victim.zombie.active||victim.psychicControlled)return;
    if(victim.fleeActive)witness.startFlee(victim.fleePosition,3.f,victim.fleeFromPlayer);
    else if(victim.threatWaiting||victim.bulletReaction.active(now)||victim.health<=0||victim.playerDamaged)
        witness.startFlee(origin,3.f,victim.threatWaiting||victim.playerDamaged);
}

inline void glance(CWalkPartner& partner,float dt,bool nearby) {
    partner.lookTime=std::max(0.f,partner.lookTime-dt);
    partner.cooldown=std::max(0.f,partner.cooldown-dt);
    if(!nearby||partner.cooldown>0||partner.lookTime>0)return;
    partner.cooldown=1.f;
    if(NativeRandomRange(partner.random,100)>80) {
        partner.lookTime=2.f+NativeRandomUnit(partner.random)*2.f;
        partner.cooldown+=partner.lookTime;
    }
}

inline void update(CGame& runtime,const CPathFind& paths,
    const std::vector<CTrafficActor>& actors,float dt,bool cinematic) {
    const size_t count=std::min(actors.size(),runtime.pedestrians.size());
    const bool enabled=runtime.extendedAndSaFeatures&&!cinematic&&!runtime.visibleArea;
    for(size_t index=0;index<count;++index) {
        auto& ped=runtime.pedestrians[index];
        auto& pair=ped.partner;
        if(!pair.paired())continue;
        const int32_t other=match(runtime,index,count);
        if(other<0) {release(ped);continue;}
        if(!pair.leader)continue;
        auto& follower=runtime.pedestrians[size_t(other)];
        auto& member=follower.partner;
        pair.index=other;member.index=int32_t(index);
        const auto& actor=actors[index];
        const auto& second=actors[size_t(other)];
        const auto& a=actor.position;
        const auto& b=second.position;
        const auto* link=AmbientPedestrianLink(paths,actor);
        const float distance=std::hypot(b.x-a.x,b.y-a.y);
        if(enabled&&distance<10.f&&std::fabs(a.z-b.z)<=1.f) {
            shareThreat(ped,follower,b,runtime.elapsed);
            shareThreat(follower,ped,a,runtime.elapsed);
        }
        if(!enabled||!available(ped,runtime.elapsed)||!available(follower,runtime.elapsed)||
            !link||link->crossesRoad||actor.crossingCommitted||!std::isfinite(distance)||
            distance>10.f||std::fabs(b.z-a.z)>1.f||actor.blockedSeconds>1.f||second.blockedSeconds>1.f) {
            release(ped);release(follower);continue;
        }
        const auto target=beside(actor,pair.rightHand);
        const float gap=std::hypot(target.x-b.x,target.y-b.y,target.z-b.z);
        if(distance>2.f||pair.blocked>0) {
            pair.blocked=gap<=.75f?0.f:pair.blocked+dt;
            if(pair.blocked>=20.f) {release(ped);release(follower);continue;}
        }
        const float angle=actor.yaw*radians,frontX=std::cos(angle),frontY=std::sin(angle);
        const float lateral=((b.x-a.x)*frontY-(b.y-a.y)*frontX)*(pair.rightHand?1.f:-1.f);
        const float along=(b.x-a.x)*frontX+(b.y-a.y)*frontY;
        const bool aligned=distance<1.5f&&lateral>.45f&&std::fabs(along)<.52f&&
            std::fabs(a.z-b.z)<.23f&&std::fabs(std::remainder(second.yaw-actor.yaw,360.f))<48.f;
        pair.grip=std::clamp(pair.grip+(aligned?4.f:-4.f)*dt,0.f,1.f);
        member.grip=pair.grip;
        const float swing=.035f*std::sin(pair.walkTime*4.5f);
        pair.hand=member.hand={(a.x+b.x)*.5f+frontX*swing,(a.y+b.y)*.5f+frontY*swing,(a.z+b.z)*.5f+1.f};
        glance(pair,dt,aligned);glance(member,dt,aligned);
        const float adjustment=gap>.25f?std::clamp(along*.65f,-.25f,.25f):0.f;
        const auto nudge=[&](float& rate,float target) {
            rate+=std::clamp(std::clamp(target,.85f,1.25f)-rate,-.625f*dt,.625f*dt);
        };
        nudge(pair.rate,1.f+adjustment);
        nudge(member.rate,1.f-adjustment);
    }
}

inline void follow(CTrafficActor& actor,const CTrafficActor& leader,
    const CWalkPartner& pair,float& speed,float headingRate,float dt,bool waiting) {
    const auto goal=beside(leader,!pair.rightHand);
    const float dx=goal.x-actor.position.x,dy=goal.y-actor.position.y;
    const float angle=leader.yaw*radians,x=std::cos(angle),y=std::sin(angle);
    const float gap=std::hypot(dx,dy);
    const float lookAhead=waiting?0.f:.9f;
    const float pace=speed*pair.rate;
    const auto step=VcsPedNavigation::step(
        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
        {goal.x+x*lookAhead,goal.y+y*lookAhead,goal.z},pace,headingRate,dt);
    actor.position={step.position[0],step.position[1],step.position[2]};
    actor.yaw=waiting&&gap<.1f?VcsPedNavigation::turn(actor.yaw,leader.yaw,headingRate,dt):step.heading;
    speed=dt>0?step.travelled/dt:0.f;
}

}
