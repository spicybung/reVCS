// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleTransition.h"
#include "src/modelinfo/VehicleModelInfo.h"
#include <array>
#include <cmath>

struct CGame;
bool revcsBeginVehicleEntry(CGame& runtime,
    const std::vector<CTrafficActor>& cars,const CVector& player,
    int32_t slot,int32_t passengerSeat=-1);

inline float RoadVehicleEntryScore(const CVector& player,float heading,
    const CVector& vehicleOrigin,const CVector& boundCentre,
    bool vcs,bool automobile) {
    // # VCS PSP 0x15FEC8..0x160010 scans the collision bound centre. At 0x15C814..0x15C90C facing is measured to the vehicle entity's origin.
    const float height=player.z-boundCentre.z;
    if(!std::isfinite(height)||!std::isfinite(heading)||
        (std::abs(height)>=2.f))return 0;
    const float distance=std::hypot(player.x-boundCentre.x,player.y-boundCentre.y);
    if(!(distance<10.f))return 0;
    const float dx=vehicleOrigin.x-player.x,dy=vehicleOrigin.y-player.y;
    if(!std::isfinite(dx)||!std::isfinite(dy))return 0;
    constexpr float degrees=57.29577951308232f;
    const float turn=std::abs(std::remainder(std::atan2(dy,dx)*degrees-heading,360.f));
    return (1.f-turn/360.f)*(10.f-distance);
}

struct CVehicleAccessState {
    bool vcs=true, twoWheels=false, boat=false, helicopter=false,hovercraft=false,jetSki=false;
    bool wrecked=false, carried=false, visible=true, driverProtected=false;
    int32_t doorLock=0;
    float upZ=1, rightZ=0, heightAboveGround=0;
    std::array<float,3> velocity{}, angularVelocity{};
};

inline bool RetailVehicleLocksOpen(bool vcs, int32_t lock, bool player=true) {
    // # Lock 3 keeps only the player out. 0x3E9930.
    if(lock==2 || lock==4 || lock==5 || lock==9)return false;
    return !(player && lock==3);
}

inline float VehicleNativeSpeedSquared(const std::array<float,3>& velocity) {
    constexpr float secondsPerNativeStep=1.0f/50.0f;
    float squared=0;
    for(float component:velocity) {
        if(!std::isfinite(component))return INFINITY;
        squared+=component*component*secondsPerNativeStep*secondsPerNativeStep;
    }
    return squared;
}

inline bool RetailVehicleCanEnter(const CVehicleAccessState& state) {
    // # Helicopters skip the tilt check. 0x3E99D0.
    if(state.wrecked || state.carried || !state.visible || state.driverProtected ||
        !RetailVehicleLocksOpen(state.vcs,state.doorLock))return false;
    if(!std::isfinite(state.upZ) ||
        (!state.twoWheels && !(state.helicopter) &&
         state.upZ>=-.1f && state.upZ<=.1f))return false;
    constexpr float limit=.2f*.2f;
    return VehicleNativeSpeedSquared(state.velocity)<=std::nextafter(limit,INFINITY) &&
        VehicleNativeSpeedSquared(state.angularVelocity)<=std::nextafter(limit,INFINITY);
}

inline bool RetailVehicleCanExit(const CVehicleAccessState& state, bool jumpExit=false) {
    // # 0x3E9BD4..0x3E9D64.
    if(state.carried || !std::isfinite(state.upZ) || state.doorLock==4)return false;
    if((state.helicopter||state.hovercraft)&&
        (!std::isfinite(state.heightAboveGround)||state.heightAboveGround>2.0f))return false;
    const bool onSide=state.upZ>=-.1f && state.upZ<=.1f;
    if(state.boat && ((!state.jetSki)))return true;
    const float speed=VehicleNativeSpeedSquared(state.velocity);
    if(onSide ? speed>=.005f : !jumpExit && speed>.005f)return false;
    const float limit=.03f;
    for(float component:state.angularVelocity) {
        if(!std::isfinite(component))return false;
        const float native=std::fabs(component)/50.0f;
        if(onSide ? native>=limit : native>limit)return false;
    }
    return true;
}

inline bool RetailVehicleCanJumpOut(const CVehicleAccessState& state,
    bool bikePassenger=false) {
    if(state.carried || state.boat || state.doorLock==4 || !std::isfinite(state.upZ))return false;
    // # CHeli::CanPedJumpOutCar, 2EB9D8: no road-speed or height window.
    if(state.helicopter)return state.upZ>=.3f;
    if(state.hovercraft) {
        // # CPlane3F9C68, model-info hover flag: planar speed strictly above .3.
        if(!std::isfinite(state.velocity[0])||!std::isfinite(state.velocity[1]))return false;
        const float x=state.velocity[0]/50.0f,y=state.velocity[1]/50.0f;
        return std::sqrt(x*x+y*y)>.3f;
    }
    const float speed=VehicleNativeSpeedSquared(state.velocity);
    if(state.twoWheels) {
        if(bikePassenger)return false;
        return state.upZ>=.3f && state.heightAboveGround<=15 && speed>=.1f && speed<=.5f;
    }
    // # Reject vehicles more than 15 m from the road. 0x3E9D68.
    return state.upZ>=.3f && (state.heightAboveGround<=15) &&
        speed>=.1f && speed<=.5f;
}

struct CBikeMountState {
    float rightZ=0,upZ=1,localForward=0,localLeft=0,moveRatio=0;
    bool rightHandSide=false,passenger=false,abandoned=true;
    bool doorSelected=false,frontSelected=false,frontAvailable=false,occupiedDriver=false;
};

inline eVehicleEntryVariant RetailBikeMountVariant(const CBikeMountState& state) {
    using Variant=eVehicleEntryVariant;
    if(!std::isfinite(state.rightZ)||!std::isfinite(state.upZ)||
        !std::isfinite(state.localForward)||!std::isfinite(state.localLeft)||
        !std::isfinite(state.moveRatio))return Variant::Normal;
    const float angle=std::fabs(std::atan2(state.localLeft,state.localForward));
    if(!state.passenger&&state.frontAvailable&&state.upZ>.3f&&std::fabs(state.rightZ)<.1f&&
        angle<.5235987901687622f&&
        (state.frontSelected||(!state.doorSelected&&(state.occupiedDriver||state.moveRatio>1.5f)))&&
        (state.localForward!=0||state.localLeft!=0))return Variant::BikeFront;
    if(state.abandoned&&(std::fabs(state.rightZ)>=.5f||state.upZ<=0)) {
        const bool liftTowardPed=state.rightHandSide?state.rightZ<0:state.rightZ>0;
        return liftTowardPed ? eVehicleEntryVariant::BikePickup :
            eVehicleEntryVariant::BikePullup;
    }
    return Variant::Normal;
}

inline unsigned VehicleSeatDoor(unsigned nativeSeat, bool rightHandSide) {
    return (nativeSeat>=2 ? 2u : 0u)+(rightHandSide ? 1u : 0u);
}

inline unsigned VehicleDoorReservation(unsigned nativeSeat,bool rightHandSide,bool twoWheels) {
    if(twoWheels)return nativeSeat==0?5u:10u;
    constexpr std::array<unsigned,4> flags{1u,4u,2u,8u};
    return flags[VehicleSeatDoor(nativeSeat,rightHandSide)];
}

inline std::array<float,3> VehicleEntrySeatTarget(const CVehicleDefinition& definition,
    eVehicleEntryVariant variant, eVehiclePhase phase, float phaseSeconds,
    bool doorMissing=false) {
    if(variant!=eVehicleEntryVariant::PassengerSideDriver)return {};
    const auto driver=definition.seatPosition(0),passenger=definition.seatPosition(1);
    float weight=1;
    if(phase==eVehiclePhase::CloseInside) {
        const float close=doorMissing?0:definition.sideTransitionTiming[1].seconds[unsigned(eVehiclePhase::CloseInside)];
        weight=definition.shuffleSeconds>0?1-std::clamp((phaseSeconds-close)/definition.shuffleSeconds,0.0f,1.0f):0;
    } else if(phase!=eVehiclePhase::GetIn)return {};
    return {(passenger[0]-driver[0])*weight,(passenger[1]-driver[1])*weight,
        (passenger[2]-driver[2])*weight};
}
