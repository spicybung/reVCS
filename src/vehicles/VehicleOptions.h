// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include "src/modelinfo/VehicleModelInfo.h"
#include "src/modelinfo/VehiclePaint.h"
#include "src/core/RetailQuirks.h"

enum class eDrivingProfile : uint8_t { Original, IV, VI };

struct CVcsVehicleControlScales { float drive=1, steering=1, brake=1; };

inline CVcsVehicleControlScales VcsVehicleControlTuning(
    eDrivingProfile profile,const CVehicleDefinition& vehicle) {
    if(profile==eDrivingProfile::Original)return {};
    const bool iv=profile==eDrivingProfile::IV;
    if(vehicle.bicycle())return iv?CVcsVehicleControlScales{.86f,.88f,1.10f}:
        CVcsVehicleControlScales{1.12f,1.14f,1.18f};
    if(vehicle.domain==eVehicleDomain::Road&&vehicle.nativeType==9)
        return iv?CVcsVehicleControlScales{.89f,.78f,1.06f}:
            CVcsVehicleControlScales{1.18f,1.18f,1.21f};
    if(vehicle.domain==eVehicleDomain::Road&&!vehicle.hasNativeHandling)
        return iv?CVcsVehicleControlScales{.90f,.76f,.90f}:
            CVcsVehicleControlScales{1.14f,1.12f,1.20f};
    if(vehicle.domain==eVehicleDomain::Water)
        return iv?CVcsVehicleControlScales{.85f,.86f,1}:
            CVcsVehicleControlScales{1.13f,1.14f,1};
    if(vehicle.domain==eVehicleDomain::Air)
        return iv?CVcsVehicleControlScales{.93f,.82f,1}:
            CVcsVehicleControlScales{1.07f,1.13f,1};
    return {};
}

struct CViVehicleTuning {
    float power, braking, grip, slidingGrip, spring, compression, rebound;
    float centerHeight, antiRoll;
};

inline CViVehicleTuning ViVehicleTuning(const CVehicleDefinition& vehicle) {
    // reVCS's own tuning, based on the original vehicle rather than donor IV data.
    {
        if(vehicle.motorcycle())return {1.13f,1.16f,1.13f,1.13f,1.05f,1.03f,1.30f,0,0};
        if(vehicle.busVehicle()||vehicle.vanVehicle()||vehicle.mass>=2500)
            return {1.08f,1.13f,1.08f,1.12f,1.08f,.97f,1.36f,.06f,.30f};
        if(vehicle.lowVehicle())return {1.16f,1.22f,1.18f,1.18f,1.16f,1.04f,1.40f,.02f,.38f};
        return {1.12f,1.18f,1.14f,1.15f,1.11f,1.00f,1.37f,.035f,.34f};
    }
}

inline float DrivingSteeringResponse(eDrivingProfile profile,bool bike) {
    if(profile==eDrivingProfile::IV)return bike?.96f:.82f;
    if(profile==eDrivingProfile::VI)return bike?1.12f:1.22f;
    return 1.0f;
}

inline float DrivingSteeringLock(eDrivingProfile profile,bool bike,
    float speed,float lock) {
    if(profile!=eDrivingProfile::VI||!std::isfinite(speed))return lock;
    const float blend=std::clamp((std::fabs(speed)-7.0f)/23.0f,0.0f,1.0f);
    return lock*(1-(bike?.22f:.40f)*blend*blend*(3-2*blend));
}

inline float VehicleWheelSteer(eDrivingProfile profile,
    const CVehicleDefinition& definition,bool front,float wheelX,
    float steering,bool handbrake,float speed) {
    const float stock=VcsRetailQuirks::wheelSteerDegrees(definition.vcsModelLayout,
        definition.handlingFlags,front,steering,handbrake);
    if(profile!=eDrivingProfile::VI||definition.nativeType!=0||definition.twoWheels()||
        definition.wheels.size()!=4||!front||!std::isfinite(wheelX)||!std::isfinite(stock)||
        !std::isfinite(speed)||std::fabs(stock)<.01f||std::fabs(stock)>55.f||
        VcsRetailQuirks::rearSteeringEnabled(definition.vcsModelLayout,
            definition.handlingFlags,handbrake))return stock;
    const float speedBlend=std::clamp((std::fabs(speed)-6.f)/16.f,0.f,1.f);
    if(speedBlend>=1.f)return stock;
    float frontMin=0,frontMax=0,frontY=0,rearY=0;
    unsigned fronts=0,rears=0;
    for(const auto& wheel:definition.wheels) {
        const float x=wheel.previewPivot[0],y=wheel.previewPivot[1];
        if(!std::isfinite(x)||!std::isfinite(y))return stock;
        if(wheel.front) {
            frontMin=fronts?std::min(frontMin,x):x;
            frontMax=fronts?std::max(frontMax,x):x;
            ++fronts;frontY+=y;
        } else {++rears;rearY+=y;}
    }
    if(fronts!=2||rears!=2)return stock;
    const float wheelbase=(frontY-rearY)*.5f,track=frontMax-frontMin;
    if(!(wheelbase>=1.f&&wheelbase<=9.f&&track>=.6f&&track<=3.5f&&track<wheelbase*.95f))
        return stock;
    if(wheelX<frontMin-.15f||wheelX>frontMax+.15f)return stock;
    constexpr float radians=.01745329251994329577f;
    const float lateral=std::clamp(wheelX,frontMin,frontMax)-(frontMin+frontMax)*.5f;
    const float tangent=std::tan(stock*radians);
    const float denominator=1+lateral*tangent/wheelbase;
    if(denominator<=.2f)return stock;
    const float corrected=std::atan(tangent/denominator)/radians;
    const float strength=1-speedBlend*speedBlend*(3-2*speedBlend);
    return stock+(std::clamp(corrected,-60.f,60.f)-stock)*strength;
}

inline void TransferAxleSpringLoad(float& a,float& b,float stiffness) {
    if(!std::isfinite(a)||!std::isfinite(b)||a<=0||b<=0||stiffness<=0)return;
    const float transfer=std::clamp((a-b)*stiffness,-a*.45f,b*.45f);
    a+=transfer;b-=transfer;
}

enum class eTrafficPaint : uint8_t { Original, Rainbow, White, Black, Pink, Chrome };

inline constexpr std::array<eTrafficPaint,6> TrafficPaintModes{
    eTrafficPaint::Original, eTrafficPaint::Rainbow, eTrafficPaint::White,
    eTrafficPaint::Black, eTrafficPaint::Pink, eTrafficPaint::Chrome};

inline const char* TrafficPaintName(eTrafficPaint paint) {
    switch(paint) {
    case eTrafficPaint::Rainbow:return "Rainbow Traffic";
    case eTrafficPaint::White:return "White Traffic";
    case eTrafficPaint::Black:return "Black Traffic";
    case eTrafficPaint::Pink:return "Pink Traffic";
    case eTrafficPaint::Chrome:return "Chrome Traffic";
    default:return "Original Traffic Colours";
    }
}

inline std::array<uint8_t,3> TrafficPaintColor(eTrafficPaint paint,
    uint32_t milliseconds,size_t slot) {
    switch(paint) {
    case eTrafficPaint::White:return {255,255,255};
    case eTrafficPaint::Black:return {12,12,12};
    case eTrafficPaint::Pink:return {255,89,165};
    case eTrafficPaint::Chrome:return {181,188,194};
    case eTrafficPaint::Rainbow: {
        const unsigned hue=(milliseconds%6000u+unsigned(slot%29u)*173u)%6000u;
        const uint8_t rise=uint8_t((hue%1000u)*255u/1000u),fall=uint8_t(255u-rise);
        switch(hue/1000u) {
        case 0:return {255,rise,0};case 1:return {fall,255,0};case 2:return {0,255,rise};
        case 3:return {0,fall,255};case 4:return {rise,0,255};default:return {255,0,fall};
        }
    }
    default:return {255,255,255};
    }
}

inline int TrafficMaterialPaintSlot(const CVehicleDefinition& definition,
    size_t material,uint32_t rgba) {
    if(material<definition.materialPaintSlots.size()&&definition.materialPaintSlots[material]>=0)
        return definition.materialPaintSlots[material];
    return (rgba>>24)==255?LeedsVehiclePaint::marker(rgba):-1;
}

struct CDragRacingTuning {
    float engine=1,forwardSpeed=1,grip=1,brakes=1,steeringResponse=1,airResistance=1;
};

inline CDragRacingTuning DragRacingTuning(bool enabled,
    const CVehicleDefinition& definition,bool localDriver,bool water) {
    if(!enabled||!localDriver||water||definition.domain!=eVehicleDomain::Road||
        definition.bicycle()||definition.nativeType<0)return {};
    if(definition.motorcycle())return {1.35f,1.15f,1.24f,1.20f,1.20f,.85f};
    return {1.60f,1.30f,1.45f,1.35f,1.35f,.72f};
}

inline float DragTransmissionSpeed(float speed,float forwardSpeedScale) {
    return speed>0?speed/std::max(1.0f,forwardSpeedScale):speed;
}

inline float DragDriveScale(float throttle,const CDragRacingTuning& tuning) {
    return throttle>0?tuning.engine:1.0f;
}
