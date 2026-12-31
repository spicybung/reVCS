// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AnimManager.h"
#include "src/vehicles/VehicleEntry.h"
#include "src/vehicles/VehicleOccupants.h"

inline bool VehicleAnimationEndRoot(const std::vector<CAnimTrack>& tracks,
    std::array<float,3>& result) {
    if(tracks.empty())return false;
    const auto& sequence=tracks.front();
    if(sequence.channelIndex!=0||sequence.keyStride==0||sequence.keys.empty()||
        (sequence.channelFlags&7u)==0)return false;
    std::array<float,3> root{};
    if(sequence.channelFlags&2u) {
        const auto& last=sequence.keys.back();
        root={last.tx,last.ty,last.tz};
        if(!std::all_of(root.begin(),root.end(),[](float value){return std::isfinite(value);}))return false;
    }
    result=root;
    return true;
}

struct CVehicleCloseClipSample {
    bool shuffle=false;
    float fraction=0;
};

inline CVehicleCloseClipSample SampleVehicleCloseClip(float fraction,
    float closeSeconds,float shuffleSeconds) {
    const float elapsed=std::clamp(fraction,0.0f,1.0f)*(closeSeconds+shuffleSeconds);
    if(closeSeconds>0&&elapsed<closeSeconds)return {false,elapsed/closeSeconds};
    return {true,shuffleSeconds>0?std::clamp((elapsed-closeSeconds)/shuffleSeconds,0.0f,1.0f):1.0f};
}

inline void OrientVehicleEntryFrame(const CVehicleDefinition& definition,
    eVehicleEntryVariant variant,eVehiclePhase phase,float fraction,VehicleMatrix& frame) {
    using Phase=eVehiclePhase;
    if(definition.twoWheels()&&variant==eVehicleEntryVariant::BikeFront&&
        phase!=Phase::Approach&&phase!=Phase::Done) {
        for(size_t axis=0;axis<3;++axis) {frame[axis]=-frame[axis];frame[4+axis]=-frame[4+axis];}
        return;
    }
    if(variant!=eVehicleEntryVariant::Normal||(!definition.motorcycle()&&definition.nativeType!=0)||
        (phase!=Phase::GetOut&&phase!=Phase::CloseOutside))return;
    const float t=phase==Phase::CloseOutside?1.f:std::clamp(fraction,0.f,1.f);
    if(t<=0)return;
    float ax=frame[9],ay=-frame[8];
    const float sine=std::hypot(ax,ay),length=std::hypot(sine,frame[10]);
    if(length<1.e-6f||(sine<1.e-6f&&frame[10]>=0))return;
    if(sine>=1.e-6f) {ax/=sine;ay/=sine;}
    else {
        const float forward=std::hypot(frame[4],frame[5]);if(forward<1.e-6f)return;
        ax=frame[4]/forward;ay=frame[5]/forward;
    }
    const float angle=std::atan2(sine,frame[10])*t*t*(3.f-2.f*t);
    const float c=std::cos(angle),sn=std::sin(angle);
    for(size_t column:{0u,4u,8u}) {
        const float x=frame[column],y=frame[column+1],z=frame[column+2];
        const float axial=(1.f-c)*(ax*x+ay*y);
        frame[column]=c*x+sn*ay*z+ax*axial;
        frame[column+1]=c*y-sn*ax*z+ay*axial;
        frame[column+2]=c*z+sn*(ax*y-ay*x);
    }
}

inline std::array<float,3> VehicleEntryPoseAnchor(const CVehicleDefinition& definition,
    eVehicleEntryVariant variant,eVehiclePhase phase,float fraction,bool doorMissing,
    const CModelPoint& start,const CModelPoint& current,const CModelPoint& end,
    const std::array<float,3>& door,float modelRotationDegrees) {
    using Phase=eVehiclePhase;
    const auto passenger=VehicleEntrySeatTarget(definition,variant,Phase::GetIn,0,doorMissing);
    if(phase==Phase::GetIn)
        return VehicleWarpMotion(start,current,end,door,passenger,fraction,modelRotationDegrees);
    if(phase==Phase::GetOut)
        return VehicleWarpMotion(start,current,end,{0,0,0},door,fraction,modelRotationDegrees);
    if(phase==Phase::CloseInside) {
        if(variant==eVehicleEntryVariant::PassengerSideDriver) {
            const float close=doorMissing?0:
                definition.sideTransitionTiming[1].seconds[unsigned(Phase::CloseInside)];
            const auto sample=SampleVehicleCloseClip(fraction,close,definition.shuffleSeconds);
            return VehicleWarpMotion(start,current,end,passenger,
                sample.shuffle?std::array<float,3>{}:passenger,sample.fraction,modelRotationDegrees);
        }
        return VehicleWarpMotion(start,current,end,{0,0,0},{0,0,0},fraction,modelRotationDegrees);
    }
    return VehicleWarpMotion(start,current,end,door,door,fraction,modelRotationDegrees);
}
