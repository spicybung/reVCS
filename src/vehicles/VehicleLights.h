// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/modelinfo/VehicleModelInfo.h"
#include "VehicleOccupants.h"
#include "VehicleLampControl.h"
#include "src/core/CheatVisuals.h"
#include "src/peds/ServiceRoles.h"
#include "VehicleSiren.h"
#include "src/renderer/effects/PickupVisual.h"
#include "src/renderer/PS2Lighting.h"
#include <algorithm>
#include <array>
#include <cmath>

struct CVehicleLampAppearance {
    std::array<uint8_t,3> color{};
    float radius=0,range=0;
    uint8_t alpha=255,texture=8;
};

inline CVehicleLampAppearance VcsHeadlampAppearance(float facing,bool xenon=false) {
    const float intensity=-facing*.5f+.3f;
    const float red=(xenon?190.0f:210.0f)*intensity;
    const float blue=(xenon?255.0f:195.0f)*intensity;
    return {{{uint8_t(std::clamp(int(red),0,255)),uint8_t(std::clamp(int(red),0,255)),
        uint8_t(std::clamp(int(blue),0,255))}},-facing*.5f+.5f,100,255,8};
}

inline CVehicleLampAppearance VcsTaillampAppearance(float facing,
    float brake,float reverse=0.f,bool runningLights=true) {
    const float boost=std::max(brake,reverse);
    const float activity=runningLights?1.f:boost;
    const float intensity=(facing*.4f+.4f+.4f*boost)*activity;
    const float radius=(facing+1)*.5f+.3f*boost;
    const uint8_t red=uint8_t(std::clamp(int(128.0f*intensity),0,255));
    const uint8_t white=uint8_t(std::lround(float(red)*reverse*(1.f-brake)));
    return {{{red,white,white}},radius,50,255,8};
}

struct CVehicleLampState {
    bool headlights=false,braking=false,reversing=false,engine=false;
    std::array<uint8_t,4> damage{};
    bool siren=false;
    eServiceRole serviceRole=eServiceRole::Civilian;
    float clockSeconds=0,steeringAngle=0;
    float brakeAmount=-1.f,reverseAmount=-1.f;
    bool riderLights=false,blueFlame=false;

    float brakeLevel() const {return engine?(brakeAmount<0?float(braking):brakeAmount):0.f;}
    float reverseLevel(bool motorcycle) const {
        return engine&&!motorcycle?(reverseAmount<0?float(reversing&&!braking):reverseAmount):0.f;
    }
};

inline CVehicleLampState VehicleLampState(const CGame& runtime,
    const CVehicle& vehicle,size_t slot,float clockSeconds) {
    const auto control=ResolveVehicleLampControl(runtime,vehicle,slot);
    float brakeRequest=VehicleBrakeLampRequest(control.braking,
        vehicle.coopControlled?-1.f:vehicle.brakeLampPressure);
    const bool traffic=vehicle.hasDriver&&!vehicle.coopControlled&&!vehicle.missionDriver&&
        (runtime.occupiedVehicle<0||size_t(runtime.occupiedVehicle)!=slot);
    auto& signal=vehicle.lampSignal;
    if(traffic&&vehicle.brakeLampPressure>=0.f) {
        const float threshold=signal.brake>.12f?.07f:.15f;
        brakeRequest=std::clamp((vehicle.brakeLampPressure-threshold)/.16f,0.f,1.f);
        if(!control.braking)brakeRequest=0.f;
        if(std::abs(vehicle.speed)<.7f&&control.braking)brakeRequest=1.f;
    }
    if(traffic&&signal.initialized&&control.engine) {
        const float dt=runtime.elapsed-signal.seconds;
        if(dt>0&&dt<.5f&&brakeRequest<signal.brake)
            brakeRequest=std::max(brakeRequest,signal.brake*std::exp(-4.f*dt));
    }
    signal.update(runtime.elapsed,control.engine,brakeRequest,float(control.reversing));
    const auto role=VehicleSirenRole(runtime,vehicle);
    const bool rider=runtime.riderVicActive()&&vehicle.riderPaint.entered>=0&&!vehicle.charred&&
        EmergencySirenRole(role);
    // # Flash during takeover without switching the siren audio or mission flag.
    const bool flash=vehicle.siren||(rider&&vehicle.riderPaint.transforming());
    return {control.headlights,signal.brake>0.f,signal.reverse>0.f,control.engine,
        vehicle.lightDamage,flash,role,clockSeconds,
        vehicle.steeringAngle,signal.brake,signal.reverse,rider,runtime.health>=100};
}

struct CVehicleLightFrame {
    CVcsPickupVisual sprites,emergency;
    CPickupGroundGlow beam;
    std::array<CPs2PointLight,4> pointLights{};
    size_t pointLightCount=0,emergencyPointLightBegin=0,rearSpriteBegin=0;
    std::array<std::array<float,3>,2> tailPosition{};
    std::array<float,2> tailVisibility{};
    unsigned redTails=0;
    float tailTrailStrength=0.f;
    std::array<std::array<float,3>,2> headPosition{};
    std::array<float,2> headVisibility{};
    unsigned whiteHeads=0;
};

inline CVehicleLightFrame VcsVehicleLights(const CVehicleDefinition& definition,
    const VehicleMatrix& frame,const CVehicleLampState& state,
    const std::array<float,3>& camera) {
    CVehicleLightFrame result;
    if(definition.domain!=eVehicleDomain::Road)return result;
    for(float value:frame)if(!std::isfinite(value))return result;
    const bool motorcycle=definition.twoWheels();
    auto forward=std::array<float,3>{frame[4],frame[5],frame[6]};
    const float forwardLength=std::hypot(forward[0],forward[1],forward[2]);
    if(forwardLength<=.0001f)return result;
    for(auto& component:forward)component/=forwardLength;
    std::array<float,3> relative{frame[12]-camera[0],frame[13]-camera[1],frame[14]-camera[2]};
    const float distance=std::hypot(relative[0],relative[1],relative[2]);
    float facing=0;
    if(distance>0)for(size_t axis=0;axis<3;++axis)facing+=relative[axis]/distance*forward[axis];
    facing=std::clamp(facing,-1.0f,1.0f);
    const auto transform=[&](std::array<float,3> point) {
        return VehicleTransformPoint(frame,point);
    };
    const auto valid=[](const std::array<float,3>& point) {
        return std::any_of(point.begin(),point.end(),[](float value){return value!=0;})&&
            std::all_of(point.begin(),point.end(),[](float value){return std::isfinite(value);});
    };
    const auto add=[&](const std::array<float,3>& position,const CVehicleLampAppearance& appearance,
        float pullAway=1.5f) {
        if(result.sprites.coronaCount>=result.sprites.coronas.size())return;
        auto& corona=result.sprites.coronas[result.sprites.coronaCount++];
        corona.position=position;corona.color=appearance.color;corona.radius=appearance.radius;
        corona.range=appearance.range;corona.alpha=appearance.alpha;corona.texture=appearance.texture;
        corona.pullAway=pullAway;corona.clampDepthBias=true;
    };
    const bool headlights=state.headlights&&state.engine;
    const float brake=state.brakeLevel(),reverse=state.reverseLevel(motorcycle);
    const float tailActivity=headlights?1.f:std::max(brake,reverse);
    result.tailTrailStrength=(.78f+.17f*brake)*(headlights?1.f:brake)*(1.f-reverse);
    const bool frontIntact=motorcycle?!state.damage[0]:!state.damage[0]||!state.damage[1];
    const auto& head=definition.dummyPositions[0];
    if(definition.hasNativeDummies&&headlights&&frontIntact&&valid(head)) {
        const bool xenon=(definition.handlingFlags&0x400000u)!=0;
        const auto appearance=VcsHeadlampAppearance(facing,xenon);
        const auto appendHead=[&](int side) {
            if(state.damage[size_t(side)])return;
            auto local=head;
            if(!motorcycle)local[0]=side?head[0]:-head[0];
            auto position=transform(local);
            float lampFacing=0;
            for(size_t axis=0;axis<3;++axis)lampFacing+=(camera[axis]-position[axis])*forward[axis];
            const float lampDistance=std::hypot(position[0]-camera[0],position[1]-camera[1],position[2]-camera[2]);
            if(lampDistance<=.0001f)return;
            const float fade=VehicleLampFacingFade(lampFacing/lampDistance);
            if(fade<=0)return;
            auto visible=appearance;
            for(auto& channel:visible.color)channel=uint8_t(std::lround(float(channel)*fade));
            for(size_t axis=0;axis<3;++axis)position[axis]+=.025f*forward[axis];
            result.headPosition[size_t(side)]=position;
            result.headVisibility[size_t(side)]=fade;
            result.whiteHeads|=1u<<side;
            add(position,visible,.20f);
            const float flareFade=std::clamp((-facing-.94f)/.03f,0.0f,1.0f)*
                std::clamp((50.0f-distance)/5.0f,0.0f,1.0f)*fade;
            if(flareFade>0) {
                auto tint=xenon?std::array<uint8_t,3>{150,150,195}:
                    std::array<uint8_t,3>{160,160,140};
                for(auto& channel:tint)channel=uint8_t(std::lround(float(channel)*flareFade));
                add(position,{tint,motorcycle?1.2f:.3f,90,uint8_t(motorcycle&&!xenon?192:255),4},.20f);
            }
        };
        appendHead(0);if(!motorcycle)appendHead(1);
        auto& light=result.pointLights[result.pointLightCount++];
        light.position={frame[12],frame[13],frame[14]};light.direction=forward;
        light.color={1,1,1};light.radius=20;light.type=1;
        const float planar=std::hypot(forward[0],forward[1]);
        if(planar>.0001f) {
            const float x=forward[0]/planar,y=forward[1]/planar;
            const float length=motorcycle?4.5f:7.0f;
            float halfWidth=motorcycle?2.0f:3.5f;
            auto& beam=result.beam;
            beam.position={frame[12]+x*(head[1]+length),frame[13]+y*(head[1]+length),frame[14]+2};
            if(!motorcycle&&bool(state.damage[0])!=bool(state.damage[1])) {
                const float side=state.damage[0]?1.0f:-1.0f;
                halfWidth*=.5f;
                beam.position[0]+=frame[0]*halfWidth*side;
                beam.position[1]+=frame[1]*halfWidth*side;
            }
            beam.frontX=x*length;beam.frontY=y*length;
            beam.sideX=-y*halfWidth;beam.sideY=x*halfWidth;
            beam.color={145,145,145};beam.downDistance=7;beam.upDistance=0;beam.range=40;
            beam.visible=true;
        }
    }
    result.rearSpriteBegin=result.sprites.coronaCount;
    const auto& tail=definition.dummyPositions[1];
    const bool tailIntact=motorcycle?!state.damage[2]:!state.damage[2]||!state.damage[3];
    if(definition.hasNativeDummies&&tailActivity>0.f&&tailIntact&&valid(tail)) {
        {
            const auto appearance=VcsTaillampAppearance(facing,brake,reverse,headlights);
            const auto appendTail=[&](int side) {
                if(state.damage[size_t(side+2)])return;
                auto local=tail;
                if(!motorcycle)local[0]=side?tail[0]:-tail[0];
                auto position=transform(local);
                float lampFacing=0;
                for(size_t axis=0;axis<3;++axis)lampFacing+=(position[axis]-camera[axis])*forward[axis];
                if(result.tailTrailStrength>0.f) {
                    result.redTails|=1u<<side;
                    for(size_t axis=0;axis<3;++axis)
                        result.tailPosition[side][axis]=position[axis]-.025f*forward[axis];
                }
                const float lampDistance=std::hypot(position[0]-camera[0],position[1]-camera[1],position[2]-camera[2]);
                if(lampDistance<=.0001f)return;
                const float fade=VehicleLampFacingFade(lampFacing/lampDistance);
                result.tailVisibility[side]=fade;
                if(fade<=0)return;
                auto visible=appearance;
                for(auto& channel:visible.color)channel=uint8_t(std::lround(float(channel)*fade));
                for(size_t axis=0;axis<3;++axis)position[axis]-=.025f*forward[axis];
                // # A small depth bias keeps the sprite on the lamp during close camera movement.
                add(position,visible,.20f);
            };
            appendTail(0);if(!motorcycle)appendTail(1);
        }
        auto& light=result.pointLights[result.pointLightCount++];
        light.position={frame[12]-forward[0]*4,frame[13]-forward[1]*4,frame[14]-forward[2]*4};
        const float rearIntensity=(.6f+.4f*brake)*tailActivity;
        const float white=rearIntensity*reverse*(1.f-brake);
        light.color={rearIntensity,white,white};
        light.radius=7.f+3.f*brake;light.type=0;light.rearVehicleLamp=true;
    }
    result.emergencyPointLightBegin=result.pointLightCount;
    auto role=state.serviceRole;
    if(role==eServiceRole::Civilian)
        role=NativeVehicleSirenRole(definition.modelId,definition.vcsModelLayout);
    if(!state.siren||!EmergencySirenRole(role)||!std::isfinite(state.clockSeconds))return result;
    const uint32_t milliseconds=uint32_t(std::fmod(std::max(0.0,double(state.clockSeconds))*1000.0,1024.0));
    const auto appendEmergency=[&](std::array<float,3> position,std::array<uint8_t,3> color) {
        if(result.emergency.coronaCount>=result.emergency.coronas.size())return;
        auto& corona=result.emergency.coronas[result.emergency.coronaCount++];
        corona.position=position;corona.color=color;corona.radius=.4f;corona.range=50;
        corona.alpha=255;corona.texture=0;corona.pullAway=1.5f;
    };
    std::array<uint8_t,3> first{255,0,0},second{0,0,255};
    // # Keep each service's flash timing and fork positions. Only the palette changes.
    if(state.riderLights) {
        first=state.blueFlame?std::array<uint8_t,3>{24,89,255}:std::array<uint8_t,3>{255,57,4};
        second=state.blueFlame?std::array<uint8_t,3>{91,221,255}:std::array<uint8_t,3>{255,184,34};
    }
    const bool undercover=role==eServiceRole::Fbi||role==eServiceRole::Vice||
        role==eServiceRole::Dea;
    if(undercover) {
        // # VCS 144F54: the unmarked car's lamp is on its dashboard and faces forward.
        if((milliseconds&0x100u)&&facing<0)
            appendEmergency(transform({.4f,.6f,.3f}),state.riderLights?first:role==eServiceRole::Vice?
                std::array<uint8_t,3>{255,70,70}:std::array<uint8_t,3>{0,0,255});
        return result;
    }
    if(motorcycle) {
        if(definition.modelId!=191)return result;
        // # SLUS-21590 343478..3435AC; the first two lamps belong to the fork node.
        constexpr std::array<std::array<float,3>,5> positions{{
            {{-.237f,.423f,0}},{{.234f,.423f,0}},{{.310f,-1.043f,.954f}},
            {{-.275f,-1.386f,.200f}},{{.268f,-1.386f,.200f}}}};
        for(size_t index=0;index<positions.size();++index) {
            const unsigned phase=((milliseconds+uint32_t(index)*64u)>>8u)&3u;
            if(phase!=0&&phase!=2)continue;
            auto local=positions[index];
            if(index<2) {
                if(!definition.hasSirenForkFrame)continue;
                const float angle=std::isfinite(state.steeringAngle)?
                    -state.steeringAngle*.01745329251994329577f:0.0f;
                const float cosine=std::cos(angle),sine=std::sin(angle);
                local={local[0]*cosine-local[1]*sine,local[0]*sine+local[1]*cosine,local[2]};
                local=VehicleTransformPoint(definition.sirenForkFrame,local);
            }
            appendEmergency(transform(local),phase==0?first:second);
        }
    } else {
        // # SLUS-21590 144340..1444E0.
        std::array<float,3> endpoint{.47f,-.4f,1.0f};
        if(role==eServiceRole::Swat)endpoint={.7f,.98f,1.55f};
        else if(role==eServiceRole::Paramedic) {
            endpoint={.95f,.64f,1.6f};if(!state.riderLights)second={255,255,255};
        } else if(role==eServiceRole::Firefighter) {
            endpoint={.91f,1.7f,1.86f};if(!state.riderLights)second={255,255,0};
        }
        for(unsigned index=0;index<4;++index) {
            const unsigned phase=((milliseconds+index*64u)>>8u)&3u;
            if(phase!=0&&phase!=2)continue;
            auto local=endpoint;
            local[0]=endpoint[0]*(float(index)*2.0f-3.0f)/3.0f;
            appendEmergency(transform(local),phase==0?first:second);
        }
    }
    if(result.pointLightCount<result.pointLights.size()) {
        const auto& color=(milliseconds&0x200u)?second:first;
        const uint32_t half=milliseconds&0x1FFu;
        const float envelope=half<100u?float(half)*.01f:half>412u?float(512u-half)*.01f:1.0f;
        auto& light=result.pointLights[result.pointLightCount++];
        light.position=transform({0,0,2});light.radius=12;light.type=0;
        for(size_t axis=0;axis<3;++axis)
            light.color[axis]=float(uint8_t(float(color[axis]/6u)*envelope))*.02f;
    }
    return result;
}

inline CVcsPickupVisual VisibleVehicleLampSprites(const CVehicleLightFrame& lights,
    bool hideHeadlampSprites) {
    auto sprites=lights.sprites;
    if(hideHeadlampSprites) {
        const size_t begin=std::min(lights.rearSpriteBegin,sprites.coronaCount);
        for(size_t index=begin;index<sprites.coronaCount;++index)
            sprites.coronas[index-begin]=sprites.coronas[index];
        sprites.coronaCount-=begin;
    }
    return sprites;
}

template<class Actors>
inline void RegisterVehiclePointLights(CPs2PointLights& output,
    const CGame& runtime,const Actors& actors,const std::array<float,3>& camera,
    float trafficDensity=1,int occupiedVehicle=-1,float clockSeconds=0.0f) {
    for(size_t index=0;index<runtime.vehicles.size()&&index<actors.size();++index) {
        const auto& vehicle=runtime.vehicles[index];
        if(CheatHideVehicle(runtime,vehicle,index))continue;
        const auto& actor=actors[index];
        if(actor.water||vehicle.health<=0||vehicle.charred||!vehicle.visible||!vehicle.clumpVisible||
            !vehicle.renderAlpha)continue;
        if(trafficDensity<=0&&vehicle.scriptHandle<0&&vehicle.generator<0&&vehicle.savedGarage<0&&
            !vehicle.coopControlled&&int(index)!=occupiedVehicle)continue;
        const auto& definition=vehicle.nativeDefinition;
        const auto mesh=VehicleRenderFrame(definition,
            {actor.position.x,actor.position.y,actor.position.z},actor.yaw,definition.previewMinimumZ,
            vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
            false,vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
        const auto frame=VehicleMatrixProduct(mesh,definition.previewRoot);
        const auto lights=VcsVehicleLights(definition,frame,
            VehicleLampState(runtime,vehicle,index,clockSeconds),camera);
        for(size_t light=0;light<lights.pointLightCount;++light)
            Ps2RegisterPointLight(output,lights.pointLights[light],camera);
    }
}
