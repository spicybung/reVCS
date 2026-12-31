// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "PS2Lighting.h"
#include "src/core/RetailQuirks.h"
#include "src/vehicles/VehicleExhaust.h"
#include "ShadowProjection.h"
#include "src/vehicles/VehicleLampControl.h"

namespace StreetLighting {
using Point=std::array<float,3>;

inline constexpr std::array<Point,9> palette{{
    {1.00f,.05f,.18f},{.08f,.42f,1.00f},{.20f,1.00f,.05f},
    {1.00f,.30f,.02f},{.60f,.07f,1.00f},{.03f,.95f,.96f},
    {1.00f,.05f,.65f},{1.00f,.84f,.06f},{.12f,1.00f,.58f}
}};

struct Effect {
    Point color{};
    std::array<CActorShadow,2> strips{};
    std::array<Point,2> exhausts{};
    size_t exhaustCount=0;
    Point forward{},right{},up{};
    float neon=0,boost=0,jetLength=0,jetRadius=0;
};

inline void locateExhausts(Effect& effect,const CVehicle& car,
    const CVector& position,const VehicleMatrix& frame) {
    const auto& model=car.nativeDefinition;
    if(model.vcsModelLayout) {
        if(!VcsRetailQuirks::exhaustEnabled(true,model.modelFlags))return;
        const auto native=VcsExhaustPositions(model,frame,
            VcsRetailQuirks::doubleExhaust(true,model.modelFlags));
        effect.exhausts=native.positions;
        effect.exhaustCount=native.count;
    } else {
        if(model.modelFlags&0x100000u)return;
        if(!model.hasNativeDummies) {
            effect.exhausts[0]={position.x-frame[4]*car.halfLength,
                position.y-frame[5]*car.halfLength,position.z+.2f};
            effect.exhaustCount=1;
            return;
        }
        auto nozzle=model.dummyPositions[4];
        if(nozzle==Point{}||!std::all_of(nozzle.begin(),nozzle.end(),[](float n){return std::isfinite(n);}))return;
        effect.exhausts[effect.exhaustCount++]=VehicleTransformPoint(frame,nozzle);
        if(model.modelFlags&0x100u) {
            nozzle[0]=-nozzle[0];
            effect.exhausts[effect.exhaustCount++]=VehicleTransformPoint(frame,nozzle);
        }
    }
    if(effect.exhaustCount==2&&effect.exhausts[0]==effect.exhausts[1])effect.exhaustCount=1;
}

inline float nightStrength(float hour) {
    if(!std::isfinite(hour)||hour<0||hour>24)return 0;
    const float t=std::clamp(std::max(6.5f-hour,hour-19.0f),0.0f,1.0f);
    return t*t*(3-2*t);
}

template<class Draw>
void visit(const CGame& runtime,const CScriptWorld& world,
    const std::vector<CTrafficActor>& actors,size_t assetCount,
    const CVector& eye,const Draw& draw) {
    if(!runtime.extendedAndSaFeatures||world.cutscene.playing)return;
    const float night=nightStrength(runtime.clockHour);
    const size_t count=std::min(actors.size(),runtime.vehicles.size());
    for(size_t slot=0;slot<count;++slot) {
        const auto& car=runtime.vehicles[slot];
        const auto& definition=car.nativeDefinition;
        const bool neon=night>0&&car.streetMods.neon&&car.grounded&&!definition.twoWheels();
        const bool boost=car.streetMods.nitro.active()&&std::isfinite(car.throttle);
        if(!neon&&!boost)continue;
        const auto& actor=actors[slot];
        if(!car.visible||!car.clumpVisible||!car.renderAlpha||actor.water||car.model>=assetCount||
            !car.engineOn||!VehicleLampOperational(car)||car.water.immersion>0||
            definition.domain!=eVehicleDomain::Road||definition.bicycle()||
            CheatHideVehicle(runtime,car,slot))continue;
        if(car.scriptHandle>=0) {
            const auto script=world.missionVehicles.find(car.scriptHandle);
            if(script!=world.missionVehicles.end()&&
                (script->second.deleted||script->second.wrecked||!script->second.alive))continue;
        } else if(world.carDensityMultiplier<=0&&car.generator<0&&car.savedGarage<0&&
            !car.coopControlled&&int(slot)!=runtime.occupiedVehicle)continue;
        const auto& p=actor.position;
        const float distance=std::hypot(p.x-eye.x,p.y-eye.y,p.z-eye.z);
        if(!std::isfinite(distance)||distance>=42)continue;
        const auto* bounds=definition.collision.get();
        const float width=bounds?(bounds->maximum.x-bounds->minimum.x)*.5f:car.halfWidth;
        const float length=bounds?(bounds->maximum.y-bounds->minimum.y)*.5f:car.halfLength;
        const float center=bounds?(bounds->maximum.y+bounds->minimum.y)*.5f:0;
        if(!(width>0&&width<5&&length>0&&length<16)||!std::isfinite(center))continue;
        if(world.sphereOnScreen&&!world.sphereOnScreen({p.x,p.y,p.z},std::hypot(width,length)+2))continue;
        const auto frame=VehicleMatrixProduct(VehicleRenderFrame(definition,
            {p.x,p.y,p.z},actor.yaw,definition.previewMinimumZ,car.suspension,
            car.bodyRoll-car.roadRoll,car.bodyPitch+car.roadPitch,false,nullptr,car.bikeVisualLean),
            definition.previewRoot);
        if(!std::all_of(frame.begin(),frame.end(),[](float n){return std::isfinite(n);}))continue;
        const float fade=std::min(1.f,(42-distance)/16)*car.renderAlpha/255.f;
        const float height=definition.hasNativeSuspension?definition.nativeRideHeight:
            definition.previewRoot[14]-definition.previewMinimumZ;
        Effect effect;
        effect.right={frame[0],frame[1],frame[2]};
        effect.forward={frame[4],frame[5],frame[6]};
        effect.up={frame[8],frame[9],frame[10]};
        if(neon&&frame[10]>.55f) {
            effect.neon=night*fade;
            effect.color=palette[car.streetMods.palette%palette.size()];
            for(size_t side=0;side<2;++side) {
                auto& strip=effect.strips[side];
                strip.position=VehicleTransformPoint(frame,{(side?.78f:-.78f)*width,center,-height});
                strip.texture="shad_exp";
                strip.opacity=effect.neon;
                strip.halfWidth=1.5f;
                strip.halfLength=length*1.36f;
                strip.nativeAxes=true;
                strip.front={frame[4]*strip.halfLength,frame[5]*strip.halfLength};
                strip.side={frame[0]*strip.halfWidth,frame[1]*strip.halfWidth};
                // # Stay on the road directly beneath the chassis, including on overpasses.
                strip.maximumDrop=strip.projectionHeight=.75f;
            }
        }
        if(boost)locateExhausts(effect,car,p,frame);
        if(effect.exhaustCount) {
            const float gas=std::clamp(car.throttle,0.f,1.f);
            const float pulse=std::sin(float(world.gameMilliseconds%1000)*.06911504f);
            effect.boost=fade*(.62f+.38f*gas);
            effect.jetLength=.19f+.85f*gas+(.02f+.06f*gas)*pulse;
            effect.jetRadius=.065f+.05f*gas;
        }
        if(effect.neon>0||effect.boost>0)draw(effect);
    }
}

template<class Emit>
void lights(const Effect& effect,const Emit& emit) {
    if(effect.neon>0)for(const auto& strip:effect.strips) {
        CPs2PointLight light;
        light.position=strip.position;
        light.position[2]+=.20f;
        light.radius=1.65f;
        for(size_t axis=0;axis<3;++axis)light.color[axis]=effect.color[axis]*effect.neon*.58f;
        emit(light);
    }
    if(effect.boost>0) {
        CPs2PointLight light;
        for(size_t axis=0;axis<3;++axis) {
            const float outlet=effect.exhaustCount==1?effect.exhausts[0][axis]:
                (effect.exhausts[0][axis]+effect.exhausts[1][axis])*.5f;
            light.position[axis]=outlet-effect.forward[axis]*effect.jetLength*.4f;
        }
        light.color={.04f*effect.boost,.36f*effect.boost,effect.boost};
        light.radius=1.8f;
        emit(light);
    }
}
}
