// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace VcsChimera {

using Point = CVector;

enum class Motion : uint8_t { Crawl, Drop, Strike, Turn };

struct State {
    bool active = false;
    bool insideLastFrame = false;
    Motion motion = Motion::Crawl;
    float health = 0;
    Point position{};
    Point normal{0,0,1};
    Point forward{0,1,0};
    float cooldown = 0;
    float strikeTime = 0;
    Point path[2]{};
    uint8_t detourStep = 0;
    float dropSpeed = 0;
    float animationTime = 0;
    uint8_t animation = 0;

    template<class Archive> void saveState(Archive& archive) {
        archive(active,insideLastFrame,motion,health,position.x,position.y,position.z,
            normal.x,normal.y,normal.z,forward.x,forward.y,forward.z,cooldown,strikeTime,
            path[0].x,path[0].y,path[0].z,path[1].x,path[1].y,path[1].z,detourStep,
            dropSpeed,animationTime,animation);
    }
    bool valid() const;
};

inline Point add(Point a, Point b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Point subtract(Point a, Point b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Point scaled(Point p, float s) { return {p.x*s,p.y*s,p.z*s}; }
inline float dot(Point a, Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline float size(Point p) { return std::sqrt(dot(p,p)); }
inline bool finite(Point p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
inline Point unit(Point p) {
    const float length=size(p);
    return length>1.e-5f&&std::isfinite(length)?scaled(p,1.f/length):Point{};
}
inline Point tangent(Point direction, Point normal) {
    return unit(subtract(direction,scaled(normal,dot(direction,normal))));
}

inline bool State::valid() const {
    return uint8_t(motion)<=uint8_t(Motion::Turn)&&animation<=2&&
        finite(position)&&finite(normal)&&finite(forward)&&
        std::fabs(size(normal)-1.f)<.01f&&std::fabs(size(forward)-1.f)<.01f&&
        std::fabs(dot(normal,forward))<.01f&&std::isfinite(health)&&health>=0&&health<=150&&
        (!active||(insideLastFrame&&health>0))&&(active||health==0)&&
        std::isfinite(cooldown)&&cooldown>=0&&cooldown<=1.31f&&
        std::isfinite(strikeTime)&&strikeTime>=0&&strikeTime<=.901f&&
        detourStep<=2&&finite(path[0])&&finite(path[1])&&
        std::isfinite(dropSpeed)&&dropSpeed>=0&&dropSpeed<=8&&
        std::isfinite(animationTime)&&animationTime>=0;
}
inline int clipIndex(const State& state) { return state.animation; }
inline float clipTime(const State& state) { return state.animationTime; }

constexpr float CrawlSpeed = 1.9f;
constexpr float TurnRadius = .85f;
constexpr float BodyOffset = .48f;
constexpr float HitRadius = .45f;
constexpr float GripHalfWidth = .80f;
constexpr float MeleeReach = 1.45f;

inline Point bodyCenter(const State& state) {
    return add(state.position,scaled(state.normal,BodyOffset));
}

struct ContactPlane {
    Point position{};
    Point normal{};
};

inline unsigned contactPlanes(const State& state, std::array<ContactPlane,2>& planes) {
    if(!state.active||state.motion==Motion::Drop||(state.motion==Motion::Strike&&state.dropSpeed>0))return 0;
    if(state.motion!=Motion::Turn) {
        planes[0]={state.position,state.normal};
        return 1;
    }
    const Point center=add(state.position,scaled(state.normal,TurnRadius));
    for(size_t i=0;i<2;++i)planes[i]={state.path[i],unit(subtract(center,state.path[i]))};
    return 2;
}

inline float clingWeight(const State& state) {
    const float slope=1.f-std::clamp(state.normal.z,0.f,1.f);
    float amount=slope*slope*(3.f-2.f*slope);
    if(state.dropSpeed>0)amount*=std::clamp(1.f-state.dropSpeed/5.f,0.f,1.f);
    if(state.motion==Motion::Strike)amount*=std::clamp(1.f-state.strikeTime/(10.f/30.f),0.f,1.f);
    return amount;
}

template<class Trace>
bool surface(Trace& trace, Point from, Point to, Point& contact, Point& normal) {
    if(!trace(from,to,contact,normal)||!finite(contact)||!finite(normal))return false;
    normal=unit(normal);
    if(size(normal)<.9f)return false;
    if(dot(normal,subtract(to,from))>0)normal=scaled(normal,-1);
    return true;
}

inline void attach(State& state, Point contact, Point normal, Point direction) {
    state.position=contact;
    state.forward=tangent(direction,normal);
    if(size(state.forward)<.9f)state.forward=tangent(state.normal,normal);
    if(size(state.forward)<.9f)state.forward=tangent({0,1,0},normal);
    if(size(state.forward)<.9f)state.forward=tangent({1,0,0},normal);
    if(dot(state.normal,normal)<.65f)state.detourStep=0;
    state.normal=normal;
    state.motion=Motion::Crawl;
    state.dropSpeed=0;
}

inline Point posePoint(const State& state, float forward, float outward) {
    return add(state.position,add(scaled(state.forward,forward),scaled(state.normal,outward)));
}

template<class Trace>
bool canStrike(const State& state, Point playerTorso, Trace& trace) {
    const Point origin=posePoint(state,.15f,1.95f);
    Point hit{},normal{};
    return size(subtract(playerTorso,origin))<=MeleeReach&&!trace(origin,playerTorso,hit,normal);
}

template<class Trace>
Point wallDirection(const State& state, Trace& trace) {
    const Point origin=bodyCenter(state);
    float closest=7.0f;
    Point selected{};
    for(int ray=0;ray<12;++ray) {
        const float angle=ray*.52359878f;
        const Point direction{std::cos(angle),std::sin(angle),0};
        Point point{},normal{};
        if(!surface(trace,origin,add(origin,scaled(direction,closest)),point,normal)||
            std::fabs(normal.z)>.45f)continue;
        const float distance=size(subtract(point,origin));
        if(distance<closest){closest=distance;selected=direction;}
    }
    return selected;
}

inline Point cross(Point a, Point b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline Point across(Point normal, Point direction) {
    return unit(cross(normal,direction));
}

template<class Trace>
bool ceilingPathClear(Point from, Point to, Point normal, Trace& trace) {
    Point hit{},obstacle{};
    const Point margin=scaled(across(normal,unit(subtract(to,from))),GripHalfWidth);
    return !trace(from,to,hit,obstacle)&&
        !trace(add(from,margin),add(to,margin),hit,obstacle)&&
        !trace(subtract(from,margin),subtract(to,margin),hit,obstacle);
}

template<class Trace>
Point ceilingDirection(State& state, Point center, Point target, Trace& trace) {
    const Point toward=subtract(target,center);
    const Point goal=add(center,subtract(toward,scaled(state.normal,dot(toward,state.normal))));
    const Point direct=unit(subtract(goal,center));
    if(ceilingPathClear(center,goal,state.normal,trace)) {
        state.detourStep=0;
        return direct;
    }
    if(state.detourStep&&size(subtract(state.path[state.detourStep-1],center))<.15f)
        state.detourStep=state.detourStep==1?2:0;
    if(!state.detourStep) {
        const Point side=across(state.normal,direct);
        for(float distance=.75f;distance<=8.25f&&!state.detourStep;distance+=.5f) {
            for(float sign:{1.f,-1.f}) {
                const Point displacement=scaled(side,distance*sign);
                const Point first=add(center,displacement),second=add(goal,displacement);
                if(!ceilingPathClear(center,first,state.normal,trace)||
                    !ceilingPathClear(first,second,state.normal,trace)||
                    !ceilingPathClear(second,goal,state.normal,trace))continue;
                state.path[0]=first;state.path[1]=second;state.detourStep=1;
                break;
            }
        }
    }
    return state.detourStep?unit(subtract(state.path[state.detourStep-1],center)):direct;
}

inline Point steer(State& state, Point desired, float dt) {
    const Point old=state.forward;
    const float dotProduct=std::clamp(dot(old,desired),-1.f,1.f);
    const float angle=std::acos(dotProduct);
    const float limit=dt*4.7f;
    if(angle<=limit)return desired;
    Point side=across(state.normal,old);
    if(dot(side,desired)<0)side=scaled(side,-1.f);
    state.forward=unit(add(scaled(old,std::cos(limit)),scaled(side,std::sin(limit))));
    // # A sharp turn is made on the current foothold before translating.
    return angle>.45f?Point{}:state.forward;
}

template<class Trace>
void beginTurn(State& state, Point direction, Point wallPoint, Point wallNormal, float distance, Trace& trace) {
    const float alignment=dot(direction,wallNormal);
    if(alignment>-.55f)return;
    const float distanceToWall=dot(subtract(state.position,wallPoint),wallNormal);
    const float toStart=(TurnRadius*(1.f-dot(state.normal,wallNormal))-distanceToWall)/alignment;
    if(std::fabs(toStart)>distance+.003f) {
        // # Take up the approach distance on the present plane, including old saves restored inside the approach radius.
        const Point next=add(state.position,scaled(direction,std::copysign(distance,toStart)));
        Point point{},normal{};
        if(surface(trace,add(next,scaled(state.normal,.16f)),subtract(next,scaled(state.normal,.22f)),
                point,normal)&&dot(normal,state.normal)>.9f)attach(state,point,normal,direction);
        return;
    }
    const Point start=add(state.position,scaled(direction,toStart));
    const Point center=add(start,scaled(state.normal,TurnRadius));
    const Point end=subtract(center,scaled(wallNormal,TurnRadius));
    Point actual{},normal{};
    if(!surface(trace,add(end,scaled(wallNormal,.13f)),subtract(end,scaled(wallNormal,.18f)),
            actual,normal)||dot(normal,wallNormal)<.92f)return;
    if(size(subtract(actual,end))>.035f)return;
    state.path[0]=start;
    state.path[1]=end;
    state.detourStep=0;
    state.position=start;
    state.forward=tangent(scaled(wallNormal,-1),state.normal);
    state.motion=Motion::Turn;
}

template<class Trace>
void turn(State& state, float dt, Trace& trace) {
    std::array<ContactPlane,2> planes{};
    contactPlanes(state,planes);
    const Point target=planes[1].normal;
    const Point center=add(state.position,scaled(state.normal,TurnRadius));
    const float remaining=std::acos(std::clamp(dot(state.normal,target),-1.f,1.f));
    const float angle=dt*CrawlSpeed/TurnRadius;
    if(remaining<=angle+.0001f) {
        Point hit{},normal{};
        if(surface(trace,add(planes[1].position,scaled(target,.16f)),
                subtract(planes[1].position,scaled(target,.22f)),hit,normal)&&dot(normal,target)>.9f) {
            attach(state,hit,normal,planes[0].normal);
        } else {
            state.motion=Motion::Drop;
            state.dropSpeed=0;
        }
        return;
    }
    const Point oldNormal=state.normal,oldForward=state.forward;
    state.normal=unit(subtract(scaled(oldNormal,std::cos(angle)),scaled(oldForward,std::sin(angle))));
    state.forward=tangent(add(scaled(oldForward,std::cos(angle)),scaled(oldNormal,std::sin(angle))),state.normal);
    state.position=subtract(center,scaled(state.normal,TurnRadius));
}

template<class Trace>
void crawl(State& state, float dt, Point target, Trace& trace) {
    const Point center=bodyCenter(state);
    const Point toward=subtract(target,center);
    Point direction{};
    if(state.normal.z>.65f) {
        if(state.cooldown<=0&&size(toward)>MeleeReach)direction=wallDirection(state,trace);
        if(size(direction)<.9f)direction=tangent(toward,state.normal);
    } else if(state.normal.z>-.65f) {
        direction=tangent({0,0,1},state.normal);
    } else {
        direction=ceilingDirection(state,center,target,trace);
        if(state.cooldown<=0&&std::hypot(toward.x,toward.y)<.9f&&toward.z<-.4f) {
            Point point{},normal{};
            if(!trace(center,target,point,normal)) {
                state.motion=Motion::Drop;
                return;
            }
        }
    }
    direction=tangent(direction,state.normal);
    if(size(direction)<.9f)return;
    direction=steer(state,direction,dt);
    if(size(direction)<.9f)return;
    const float distance=dt*(state.normal.z>.65f?2.5f:CrawlSpeed);
    Point contact{},normal{};
    if(surface(trace,center,add(center,scaled(direction,TurnRadius+distance)),contact,normal)) {
        if(dot(normal,state.normal)<.55f&&dot(normal,direction)<-.25f)
            beginTurn(state,direction,contact,normal,distance,trace);
        return;
    }
    const Point next=add(state.position,scaled(direction,distance));
    if(surface(trace,add(next,scaled(state.normal,.24f)),subtract(next,scaled(state.normal,.35f)),
        contact,normal)&&dot(normal,state.normal)>.55f) {
        attach(state,contact,normal,direction);
    }
}

template<class Trace>
bool fall(State& state, float dt, Trace& trace) {
    const Point center=bodyCenter(state);
    const float previousSpeed=state.dropSpeed;
    state.dropSpeed=std::min(8.f,state.dropSpeed+dt*12.f);
    const float distance=(previousSpeed+state.dropSpeed)*.5f*dt;
    Point contact{},normal{};
    if(surface(trace,center,add(center,{0,0,-distance-BodyOffset}),contact,normal)&&normal.z>.35f) {
        const Point horizontal=tangent(state.forward,normal);
        attach(state,contact,normal,horizontal);
        return true;
    }
    // # Turn the back towards the floor over the first part of the fall, keeping the body's center on its gravity trajectory while its frame rotates.
    const Point up{0,0,1};
    const float remaining=std::acos(std::clamp(state.normal.z,-1.f,1.f));
    if(remaining>.001f) {
        const float angle=std::min(remaining,dt*4.9f);
        Point toward=tangent(up,state.normal);
        if(size(toward)<.9f)toward=state.forward;
        const Point axis=across(state.normal,toward);
        const Point oldForward=state.forward;
        const Point rotated=add(add(scaled(oldForward,std::cos(angle)),
            scaled(cross(axis,oldForward),std::sin(angle))),
            scaled(axis,dot(axis,oldForward)*(1.f-std::cos(angle))));
        state.normal=unit(add(scaled(state.normal,std::cos(angle)),scaled(toward,std::sin(angle))));
        state.forward=tangent(rotated,state.normal);
    }
    const Point nextCenter=add(center,{0,0,-distance});
    state.position=subtract(nextCenter,scaled(state.normal,BodyOffset));
    return false;
}

template<class Trace>
float advance(State& state, float dt, Point playerTorso, Trace& trace) {
    state.cooldown=std::max(0.f,state.cooldown-dt);
    if(state.motion==Motion::Turn) {
        turn(state,dt,trace);
        return 0;
    }
    if(state.motion==Motion::Strike) {
        if(state.dropSpeed>0) {
            fall(state,dt,trace);
            state.motion=Motion::Strike;
        }
        const float previous=state.strikeTime;
        state.strikeTime=std::min(.9f,state.strikeTime+dt);
        // # C_ATTACK reaches the target on key 11, then recovers through key 27.
        constexpr float contactTime=11.f/30.f;
        const bool connected=previous<contactTime&&state.strikeTime>=contactTime&&
            canStrike(state,playerTorso,trace);
        if(state.strikeTime>=.9f) {
            state.motion=state.dropSpeed>0?Motion::Drop:Motion::Crawl;
            state.strikeTime=0;
            state.cooldown=.65f;
        }
        return connected?18.f:0.f;
    }
    if(state.cooldown<=0&&size(subtract(playerTorso,bodyCenter(state)))<=MeleeReach&&
        canStrike(state,playerTorso,trace)) {
        state.motion=Motion::Strike;
        state.strikeTime=0;
        return 0;
    }
    if(state.motion==Motion::Drop) {
        fall(state,dt,trace);
        return 0;
    }
    crawl(state,dt,playerTorso,trace);
    return 0;
}

template<class Roll,class Trace>
float update(State& state, float dt, bool halloween, bool playerAlive, bool insideBathroom,
    const Point& spawnFloor, const Point& playerTorso, Roll&& rollPercent, Trace&& trace) {
    if(!halloween||!insideBathroom) {state={};state.insideLastFrame=insideBathroom;return 0;}
    if(!playerAlive) {state={};state.insideLastFrame=true;return 0;}
    if(!state.insideLastFrame) {
        state.insideLastFrame=true;
        if(rollPercent()<20&&finite(spawnFloor)) {
            Point contact{},normal{};
            if(surface(trace,add(spawnFloor,{0,0,.5f}),add(spawnFloor,{0,0,-.65f}),
                contact,normal)&&normal.z>.6f) {
                state.active=true;
                state.health=150;
                attach(state,contact,normal,state.forward);
            }
        }
    }
    if(!state.active||!finite(playerTorso)||!std::isfinite(dt)||dt<=0)return 0;
    float damage=0;
    float remaining=std::min(dt,.25f);
    while(remaining>0) {
        const float step=std::min(remaining,1.f/30.f);
        const Point start=state.position;
        damage+=advance(state,step,playerTorso,trace);
        const float traveled=size(subtract(state.position,start));
        const bool clinging=state.motion!=Motion::Drop&&state.dropSpeed<=0&&clingWeight(state)>.001f;
        const bool moving=traveled>.001f||clinging;
        const auto clip=uint8_t(state.motion==Motion::Strike?2:moving?1:0);
        const float elapsed=clip==1&&clinging?traveled/CrawlSpeed:step;
        state.animationTime=state.animation==clip?state.animationTime+elapsed:0.f;
        state.animation=clip;
        remaining-=step;
    }
    return damage;
}

inline float hitRadius(const State&) { return HitRadius; }

inline bool takeDamage(State& state, float damage) {
    if(!state.active||!std::isfinite(damage)||damage<=0)return false;
    state.health=std::max(0.f,state.health-damage);
    if(state.health==0) {state={};state.insideLastFrame=true;}
    return true;
}

inline float shotFraction(const State& state, Point from, Point to, float maxFraction) {
    if(!state.active||!finite(from)||!finite(to)||!std::isfinite(maxFraction)||maxFraction<=0)
        return maxFraction;
    const Point travel=subtract(to,from);
    const float length=size(travel);
    if(!std::isfinite(length)||length<=.0001f)return maxFraction;
    const Point ray=scaled(travel,1.f/length);
    const auto sphere=[&](Point center,float radius) {
        const Point offset=subtract(from,center);
        const float projection=dot(offset,ray);
        const float discriminant=projection*projection-dot(offset,offset)+radius*radius;
        if(discriminant<0)return;
        const float root=std::sqrt(discriminant);
        if(-projection+root<0)return;
        const float fraction=std::max(0.f,-projection-root)/length;
        if(fraction<=1.f&&fraction<maxFraction)maxFraction=fraction;
    };
    // # Thorax and head centers in converted c_idle, c_move and c_attack poses.
    constexpr float anchors[3][4]={{-.10f,1.39f,.44f,1.24f},
        {-.20f,1.85f,.19f,1.98f},{-.37f,1.69f,.15f,1.95f}};
    const auto& pose=anchors[state.animation<3?state.animation:0];
    const float grip=clingWeight(state);
    const auto blendAnchor=[&](float ground,float cling) {return ground+(cling-ground)*grip;};
    const Point right=cross(state.forward,state.normal);
    sphere(add(posePoint(state,blendAnchor(pose[0],-.104f),blendAnchor(pose[1],.662f)),
        scaled(right,grip*.070f)),.50f);
    sphere(add(posePoint(state,blendAnchor(pose[2],.311f),blendAnchor(pose[3],.609f)),
        scaled(right,grip*.051f)),.40f);
    return maxFraction;
}

template<class Trace>
bool hit(State& state, const Point& from, const Point& to, float damage, Trace&& trace) {
    const float fraction=shotFraction(state,from,to,1.f);
    if(fraction>=1.f)return false;
    Point obstruction{},normal{};
    if(fraction>0&&trace(from,add(from,scaled(subtract(to,from),fraction)),obstruction,normal))
        return false;
    return takeDamage(state,damage);
}

}
