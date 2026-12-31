// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/NativeRandom.h"
#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <limits>

struct CTrafficGenerationProfile {
    float radius=0;
    float directionCosine=0;
    bool inFront=true;
    bool velocityDirection=false;
};

struct CRoadTravel {
    CVector direction{};
    float speed=0;

    bool moving() const {return speed>=.75f;}

    float minimumRange(bool vehicle) const {
        return vehicle?std::clamp(66.f+speed,70.f,102.f):std::clamp(48.f+.8f*speed,52.f,78.f);
    }

    bool ahead(const CVector& origin,const CVector& point,bool vehicle) const {
        if(!moving())return false;
        const float x=point.x-origin.x,y=point.y-origin.y;
        const float range=std::hypot(x,y);
        return range>=minimumRange(vehicle)&&x*direction.x+y*direction.y>=range*.45f;
    }

    bool distantBehind(const CVector& origin,const CVector& point,bool vehicle) const {
        if(speed<4.f)return false;
        const float x=point.x-origin.x,y=point.y-origin.y;
        return x*direction.x+y*direction.y<-(vehicle?95.f:75.f);
    }

    CTrafficGenerationProfile approachProfile() const {
        return {minimumRange(true)+4.f,.45f,true,true};
    }

    float retentionRange(float cameraRange,uint32_t frame) const {
        // # A wide or overhead camera can cull a car on its first fade-in tick.
        return moving()?std::max(cameraRange,roadProfile(frame).radius*1.5f+12.f):cameraRange;
    }

    CTrafficGenerationProfile roadProfile(uint32_t frame) const {
        return {std::clamp(89.f+speed,92.f,128.f),frame%3==0?.45f:.76f,true,true};
    }
};

inline CRoadTravel RoadTravel(float yawDegrees,float forward,float lateral) {
    const float speed=std::hypot(forward,lateral);
    if(!std::isfinite(yawDegrees)||!std::isfinite(speed)||speed<.75f)return {};
    const float angle=yawDegrees*.01745329252f,c=std::cos(angle),s=std::sin(angle);
    return {{(c*forward-s*lateral)/speed,(s*forward+c*lateral)/speed,0},speed};
}

inline float VcsCameraGenerationDistance(float fieldOfView) {
    if(!std::isfinite(fieldOfView)||fieldOfView<=0)return 0;
    return std::min(2.0f,70.0f/fieldOfView);
}

inline CTrafficGenerationProfile VcsTrafficGenerationProfile(
    bool playerVehicle,float nativeSpeed,uint32_t frame,float cameraGenerationDistance,bool steepDownwardCamera) {
    CTrafficGenerationProfile result;
    if(!std::isfinite(cameraGenerationDistance)||cameraGenerationDistance<=0||!std::isfinite(nativeSpeed))return result;
    if(steepDownwardCamera)return {55.0f,-1.0f,true,false};
    const uint32_t phase=frame&3u;
    if(playerVehicle&&nativeSpeed>.4f) {
        result.velocityDirection=true;
        result.inFront=phase!=3;
        result.directionCosine=phase<2?.85f:.707f;
    } else if(playerVehicle&&nativeSpeed>.1f) {
        result.velocityDirection=true;
        result.inFront=phase<2;
        result.directionCosine=phase==0?.85f:.707f;
    } else {
        result.inFront=(frame&1u)==0;
        result.directionCosine=.707f;
    }
    result.radius=result.inFront?110.0f*cameraGenerationDistance:40.0f;
    return result;
}

inline bool VcsTrafficCreationLink(const CVector& source,
    const CVector& target,uint16_t flags,const CVector& focus,
    const CVector& direction,const CTrafficGenerationProfile& profile,
    float& fraction,CVector& point) {
    if(profile.radius<=0||!std::isfinite(profile.radius))return false;
    const float sourceDistance=std::hypot(source.x-focus.x,source.y-focus.y);
    const float searchDistance=std::max(profile.radius*1.7f,profile.radius+70.0f);
    if(!(sourceDistance<searchDistance))return false;
    const float scale=(flags&0x100u)?1.5f:1.0f;
    const float radius=profile.radius*scale;
    const double dx=double(target.x)-source.x,dy=double(target.y)-source.y;
    const double x=double(source.x)-focus.x,y=double(source.y)-focus.y;
    const double lengthSquared=dx*dx+dy*dy;
    const double directionLength=std::hypot(direction.x,direction.y);
    if(!(lengthSquared>0&&directionLength>0))return false;

    // # Intersect the link with the generation circle before testing the travel cone.
    const double projection=x*dx+y*dy;
    const double offset=x*x+y*y-double(radius)*radius;
    const double discriminant=projection*projection-lengthSquared*offset;
    if(!(discriminant>0))return false;
    const double root=std::sqrt(discriminant);
    for(double t:{(-projection-root)/lengthSquared,(-projection+root)/lengthSquared}) {
        // # The outgoing link owns a crossing exactly at a shared path node.
        if(!(t>=0&&t<1))continue;
        const double dot=((x+t*dx)*direction.x+(y+t*dy)*direction.y)/(radius*directionLength);
        if(!(profile.inFront?dot>profile.directionCosine:dot<=profile.directionCosine))continue;
        fraction=float(t);
        point={float(source.x+dx*t),float(source.y+dy*t),float(source.z+(target.z-source.z)*t)};
        return true;
    }
    return false;
}

inline std::vector<CTrafficActor> VcsTrafficCreationCandidates(
    const CPathFind& paths,const CVector& focus,const CVector& direction,
    const CTrafficGenerationProfile& profile,bool water,size_t maximum) {
    std::vector<CTrafficActor> result;
    if(profile.radius<=0||!std::isfinite(profile.radius))return result;
    const float searchDistance=std::max(profile.radius*1.7f,profile.radius+70.0f);
    for(uint32_t index=0;index<paths.nodes.size()&&result.size()<maximum;++index) {
        const auto& source=paths.nodes[index];
        if(!source.vehicle||source.water!=water||source.disabled)continue;
        if(!(std::hypot(source.position.x-focus.x,source.position.y-focus.y)<searchDistance))continue;
        for(const auto& link:source.links) {
            if(link.target>=paths.nodes.size()||(link.nativeLanes&&!water&&link.lanes==0))continue;
            const auto& target=paths.nodes[link.target];
            if(!target.vehicle||target.water!=water||target.disabled)continue;
            float fraction=0;CVector point;
            if(!VcsTrafficCreationLink(source.position,target.position,source.flags,focus,direction,
                profile,fraction,point))continue;
            CTrafficActor actor;
            actor.vehicle=true;actor.water=water;actor.node=index;actor.nextNode=link.target;
            actor.routeSeed=(index+1)*0x9E3779B9u^link.target;
            if(!water&&link.nativeLanes) {
                actor.lane=uint8_t(actor.routeSeed%link.lanes);
                actor.laneOffset=link.oppositeLanes?(2.0f*actor.lane+1)*2.5f+link.dividerWidth:
                    (2.0f*actor.lane+1-link.lanes)*2.5f;
            }
            const float x=target.position.x-source.position.x,y=target.position.y-source.position.y;
            const float planarLength=std::hypot(x,y),z=target.position.z-source.position.z;
            if(planarLength<=0)continue;
            actor.distance=std::sqrt(x*x+y*y+z*z)*fraction;
            actor.position={point.x+y/planarLength*actor.laneOffset,
                point.y-x/planarLength*actor.laneOffset,point.z};
            actor.yaw=std::atan2(y,x)*57.295779513f;
            result.push_back(actor);
            if(result.size()>=maximum)break;
        }
    }
    return result;
}

inline uint8_t VcsTrafficSpawnRate(uint16_t sourceFlags,uint16_t targetFlags) {
    constexpr uint8_t rates[4]={0,4,7,15};
    return std::min(rates[(sourceFlags>>12)&3u],rates[(targetFlags>>12)&3u]);
}

inline float VcsTrafficCreationClearance(bool water) {
    return water?40.0f:10.0f;
}

inline float VcsTrafficRemovalDistance(float cameraGenerationDistance,bool temporaryCull,
    bool steepDownwardCamera,bool extendedRange) {
    if(!std::isfinite(cameraGenerationDistance)||cameraGenerationDistance<=0)return 0;
    float distance=temporaryCull?60.0f:160.0f*cameraGenerationDistance;
    if(steepDownwardCamera)distance=70.0f;
    return extendedRange?distance*1.5f:distance;
}

struct CParkedVehicleSecurity {
    uint16_t alarmMilliseconds=0;
    int32_t doorLock=1;
};

inline CParkedVehicleSecurity VcsParkedVehicleSecurity(uint32_t& random,
    int32_t alarm,int32_t doorLock) {
    CParkedVehicleSecurity result;
    if(NativeRandomRange(random,100)<uint8_t(alarm))result.alarmMilliseconds=UINT16_MAX;
    if(NativeRandomRange(random,100)<uint8_t(doorLock))result.doorLock=2;
    return result;
}
