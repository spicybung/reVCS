// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "RiderHandling.h"
#include "VehicleContact.h"
#include <algorithm>
#include <cmath>

namespace VcsRiderWall {

using Point=CVector;
using Ride=CVehicle::RiderWall;
using VcsVehicleContact::add;
using VcsVehicleContact::subtract;
using VcsVehicleContact::dot;
using VcsVehicleContact::scale;
using VcsVehicleContact::unit;
constexpr float halfPi=1.5707963267948966f;
constexpr Point up{0,0,1};

struct Axles {
    float front,rear,radius,height;
    float span() const {return front+rear;}
    float turnLength() const {return span()*halfPi;}
};

inline bool available(const CVehicle& bike,const CTrafficActor& actor) {
    const auto& model=bike.nativeDefinition;
    return model.motorcycle()&&model.domain==eVehicleDomain::Road&&
        model.hasNativeSuspension&&model.wheels.size()==2&&model.physicalWheels().size()==4&&
        model.wheels[0].front&&!model.wheels[1].front&&model.nativeRideHeight>0&&
        model.wheelScale>.1f&&model.wheelScale<2.f&&bike.collisionEnabled&&
        !bike.charred&&!bike.wrecked&&bike.health>0&&!bike.craneCarried&&!bike.coopControlled&&
        !bike.psychicControlled&&!bike.positionFrozen&&!actor.water&&bike.water.immersion<.2f&&
        bike.tyreStatus[0]!=VcsVehicleTyres::Missing&&bike.tyreStatus[1]!=VcsVehicleTyres::Missing;
}

inline Point offset(const Ride& ride,float outward,float height) {
    return {ride.base.x+ride.normal.x*outward,ride.base.y+ride.normal.y*outward,height};
}

inline bool wallAt(const CWorld& world,const Ride& ride,float height,float side=0) {
    auto a=offset(ride,.26f,height);
    a.x-=ride.normal.y*side;
    a.y+=ride.normal.x*side;
    Point normal{};
    const float hit=TraceNativeBuildingGround(world,a,subtract(a,scale(ride.normal,.52f)),normal);
    return std::abs(hit-.5f)<.16f&&dot(normal,ride.normal)>.98f;
}

inline bool floorAt(const CWorld& world,const Point& p,float& height) {
    Point normal{};
    uint8_t surface=0;
    const float hit=TraceNativeVehicleGround(world,add(p,up),subtract(p,up),surface,&normal);
    if(hit<=0.f||hit>=1.f||normal.z<.92f||surface==19)return false;
    height=p.z+1.f-2.f*hit;
    return true;
}

inline bool begin(const CWorld& world,const CTrafficActor& actor,
    CVehicle& bike,const Axles& axles,float seconds) {
    if(bike.speed<5.f||!bike.grounded||bike.bikeBeingPickedUp||
        (bike.bodyContact&&(bike.roadContactDeltaSpeed>.5f||bike.lastCollidedSlot>=0))||
        std::fabs(bike.lateralSpeed)>bike.speed*.45f||std::fabs(bike.bodyRoll-bike.roadRoll)>35.f||
        std::fabs(bike.bodyPitch+bike.roadPitch)>55.f)return false;
    const float angle=actor.yaw*halfPi/90.f;
    const Point forward{std::cos(angle),std::sin(angle),0};
    const auto start=add(actor.position,scale(up,.8f));
    const float reach=std::max(bike.halfLength,axles.front+axles.radius)+bike.speed*seconds+.12f;
    Point normal{};
    const float hit=TraceNativeBuildingGround(world,start,add(start,scale(forward,reach)),normal);
    if(hit<=0||hit>=1||std::fabs(normal.z)>.035f||dot(normal,forward)>-.866f)return false;
    normal=unit({normal.x,normal.y,0});
    const float distance=-dot(normal,forward)*hit*reach;
    const float pitch=std::max(0.f,bike.bodyPitch+bike.roadPitch)*halfPi/90.f;
    const float hubLift=axles.height-axles.radius;
    const float gap=distance-axles.front*std::cos(pitch)-hubLift*std::sin(pitch)-axles.radius;
    if(gap>bike.speed*seconds+.32f||gap<-.45f)return false;
    Ride ride;
    ride.normal=normal;
    ride.base=subtract(actor.position,scale(normal,distance));
    ride.base.z+=bike.suspension+hubLift*(1.f-std::cos(pitch))-axles.rear*std::sin(pitch);
    if(!floorAt(world,offset(ride,axles.radius+axles.span(),ride.base.z),ride.base.z))return false;
    // # Require a broad, continuous static face rather than a pole, railing or traffic prop.
    for(float z:{.36f,axles.radius+axles.span(),axles.radius+axles.span()+.78f})
        for(float side:{-.39f,0.f,.39f})if(!wallAt(world,ride,ride.base.z+z,side))return false;
    const Point clearance=offset(ride,1.12f,ride.base.z+.45f);
    if(TraceNativeSegment(world,clearance,add(clearance,scale(up,axles.span()+1.1f)))<1)return false;
    ride.speed=std::clamp(bike.speed,5.f,17.f);
    ride.travel=std::max(pitch*axles.span(),-gap);
    ride.active=true;
    bike.riderWall=ride;
    return true;
}

// # Follow the wheel hubs around the outer edge, maintaining the measured wheelbase.
struct Hub {
    Point centre,normal;
};
inline Hub roofHub(const Ride& ride,float radius,float travel) {
    if(travel<=0)return {offset(ride,radius,ride.roofZ+travel),ride.normal};
    if(travel>=radius*halfPi)
        return {offset(ride,radius*halfPi-travel,ride.roofZ+radius),up};
    const float t=travel/radius;
    const Point normal=add(scale(ride.normal,std::cos(t)),scale(up,std::sin(t)));
    return {add(offset(ride,0,ride.roofZ),scale(normal,radius)),normal};
}

struct Wheels {
    Hub front,rear;
};

inline Wheels pose(const Ride& ride,const Axles& a) {
    const float ground=ride.base.z+a.radius;
    if(ride.travel<a.turnLength()) {
        const float pitch=ride.travel/a.span();
        return {{offset(ride,a.radius,ground+a.span()*std::sin(pitch)),ride.normal},
            {offset(ride,a.radius+a.span()*std::cos(pitch),ground),up}};
    }
    const float height=ground+a.span()+ride.travel-a.turnLength();
    if(!ride.cresting||height<=ride.roofZ)
        return {{offset(ride,a.radius,height),ride.normal},
            {offset(ride,a.radius,height-a.span()),ride.normal}};
    const float travel=height-ride.roofZ;
    const auto front=roofHub(ride,a.radius,travel);
    float lo=travel-2*a.span(),hi=travel;
    for(int i=0;i<15;++i) {
        const float mid=(lo+hi)*.5f;
        const Point d=subtract(front.centre,roofHub(ride,a.radius,mid).centre);
        if(dot(d,d)>a.span()*a.span())lo=mid;
        else hi=mid;
    }
    return {front,roofHub(ride,a.radius,(lo+hi)*.5f)};
}

inline bool supportedRoof(const CWorld& world,Ride& ride,const Axles& a,float z) {
    float roof=0;
    if(!floorAt(world,offset(ride,-.18f,z),roof)||std::fabs(z-roof)>.45f||
        !wallAt(world,ride,roof-.12f))return false;
    for(float d:{.12f,a.span()*.5f,a.span()+.35f}) {
        const auto p=offset(ride,-d,roof);
        float support=0;
        if(!floorAt(world,p,support)||std::fabs(support-roof)>.09f||
            TraceNativeSegment(world,add(p,scale(up,.1f)),add(p,scale(up,2.f)))<1.f)return false;
    }
    for(float h:{.18f,1.f,1.68f})
        if(TraceNativeSegment(world,offset(ride,.9f,roof+h),
            offset(ride,-a.span()-.48f,roof+h))<1.f)return false;
    ride.roofZ=roof;
    ride.cresting=true;
    return true;
}

inline void release(CVehicle& bike) {
    if(!bike.riderWall.active)return;
    bike.riderWall={};
    bike.contactsValid=false;
    bike.grounded=false;
    bike.wheelContactTimers={};
    bike.wheelContactHistoryValid={};
    bike.wheelContacts={};
    bike.wheelLineFractions.fill(1.f);
    bike.verticalSpeed=bike.suspensionVelocity=0;
    bike.suspensionAnchorValid=false;
    bike.nativeVerticalDrift=0;
}

inline void place(CVehicle& bike,CTrafficActor& actor,
    const Axles& a,const Wheels& wheels,bool brake) {
    const auto& ride=bike.riderWall;
    const auto forward=unit(subtract(wheels.front.centre,wheels.rear.centre));
    const float horizontal=std::clamp(-dot(forward,ride.normal),0.f,1.f);
    const auto chassisUp=add(scale(ride.normal,forward.z),scale(up,horizontal));
    const auto centre=subtract(wheels.front.centre,scale(forward,a.front));
    // # The renderer adds nativeRideHeight along world Z before the chassis rotation.
    actor.position=add(centre,scale(chassisUp,a.height-a.radius));
    actor.position.z-=a.height;
    actor.yaw=std::atan2(-ride.normal.y,-ride.normal.x)*90.f/halfPi;
    bike.bodyPitch=std::atan2(forward.z,horizontal)*90.f/halfPi;
    bike.bodyRoll=bike.roadRoll=bike.roadPitch=bike.suspension=0;
    bike.speed=ride.speed*horizontal;
    bike.verticalSpeed=bike.suspensionVelocity=ride.speed*forward.z;
    bike.lateralSpeed=bike.yawVelocity=bike.springPitchVelocity=bike.springRollVelocity=0;
    bike.angularVelocity={};
    bike.bikeVisualLean=bike.bikeLeanInput=bike.bikeRawSteeringAngle=0;
    bike.steeringAngle=bike.steeringInput=bike.nativeVerticalDrift=0;
    bike.nativeRest={};
    bike.bikeTyreAcceleration=0;
    bike.bikeTyreAccelerationWorld={};
    bike.bikeCollisionTimeValid=false;
    bike.wheelTyreSlip={};
    bike.wheelTyreStates={};
    bike.wheelSpringImpulses={};
    bike.wheelDampingImpulses={};
    bike.braking=brake;
    bike.brakeLampPressure=-1.f;
    bike.grounded=bike.contactsValid=bike.suspensionAnchorValid=true;
    bike.suspensionAnchorZ=actor.position.z;
    for(size_t i=0;i<4;++i) {
        const auto& hub=i<2?wheels.front:wheels.rear;
        const auto& wheel=bike.nativeDefinition.physicalWheels()[i];
        bike.wheelContacts[i]=bike.wheelContactHistoryValid[i]=true;
        bike.wheelContactPoints[i]=subtract(hub.centre,scale(hub.normal,a.radius));
        bike.wheelContactNormals[i]=hub.normal;
        bike.wheelContactTimers[i]=4.f;
        bike.wheelSurfaces[i]=0;
        bike.wheelPositions[i/2]=a.radius-a.height;
        const float extension=wheel.upperZ+a.height;
        bike.wheelLineFractions[i]=std::clamp(extension/std::max(.01f,wheel.lineLength),0.f,.999f);
        bike.wheelSpringRatios[i]=std::clamp((extension-a.radius)/std::max(.01f,wheel.springLength),0.f,1.f);
    }
}

inline bool step(const CWorld& world,CTrafficActor& actor,
    CVehicle& bike,const CPadState& input,float dt,bool canStart,bool exit) {
    const auto& model=bike.nativeDefinition;
    if(!available(bike,actor)||!std::isfinite(dt)||dt<=0) {
        release(bike);
        return false;
    }
    auto& ride=bike.riderWall;
    const Axles a{model.wheels[0].previewPivot[1]-model.previewRoot[13],
        model.previewRoot[13]-model.wheels[1].previewPivot[1],model.wheelScale*.5f,model.nativeRideHeight};
    const auto pedals=input.vehiclePedalPressures();
    const bool brake=exit||input.handbrake||pedals[1]>20;
    const float throttle=brake?0:float(pedals[0])/255.f;
    if(!ride.active&&(!canStart||throttle<.35f||a.span()<.75f||a.span()>3.f||
        !begin(world,actor,bike,a,dt)))return false;
    bike.throttle=throttle;
    float remaining=std::min(dt,.1f);
    while(remaining>0.f) {
        const float seconds=std::min(remaining,.0125f);
        remaining-=seconds;
        const bool descend=ride.returning||brake;
        const float target=ride.cresting?9.f:descend?-10.f:throttle<.08f?-6.f:5.f+throttle*14.f;
        const float change=(descend?43.f:throttle<.08f?15.f:11.f)*seconds;
        ride.speed+=std::clamp(target-ride.speed,-change,change);
        const float advance=std::clamp(ride.speed,-10.f,ride.travel<a.turnLength()||ride.cresting?11.f:19.f)*seconds;
        const float next=ride.travel+advance;
        const float z=ride.base.z+a.radius+a.span()+next-a.turnLength();
        if(!ride.cresting&&advance>0&&next>=a.turnLength()) {
            if(!wallAt(world,ride,z)&&!supportedRoof(world,ride,a,z)) {
                ride.returning=true;
                ride.speed=0;
                continue;
            }
            const auto blocked=[&](float distance) {
                return TraceNativeSegment(world,offset(ride,distance,z-advance),
                    offset(ride,distance,z+.55f))<1.f;
            };
            if(!ride.cresting&&(blocked(.31f)||blocked(1.04f)||blocked(1.55f))) {
                ride.returning=true;
                ride.speed=0;
                continue;
            }
        }
        ride.travel=std::max(0.f,next);
        const float end=a.turnLength()+ride.roofZ-ride.base.z-a.radius+a.radius*halfPi;
        if(ride.cresting&&ride.travel>=end)ride.travel=end;
        if(ride.travel<=0||(ride.cresting&&ride.travel>=end))break;
    }
    const Wheels wheels=pose(ride,a);
    place(bike,actor,a,wheels,brake);
    if(ride.travel<=0||(ride.cresting&&wheels.rear.normal.z>.99999f&&bike.bodyPitch<.01f)) {
        bike.speed=brake||ride.travel<=0?0.f:std::max(0.f,ride.speed);
        bike.bodyPitch=bike.verticalSpeed=bike.suspensionVelocity=0;
        ride={};
    }
    return true;
}

}
